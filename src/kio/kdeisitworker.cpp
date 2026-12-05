// SPDX-License-Identifier: GPL-2.0-or-later
// KIO worker kdeisit: — výsledky KdeIsIt ako priečinok v Dolphine a v oknách
// Otvoriť/Uložiť všetkých KDE aplikácií.
//
//   kdeisit:faktúra                       hľadať všade
//   kdeisit:faktúra?folder=/home/ja/Doc   hľadať len v priečinku
//   kdeisit:/?q=faktúra                   to isté, dotaz ako parameter
//
// Worker nemá vlastný index: pýta sa bežiaceho KdeIsIt cez D-Bus
// (sk.martinsky.kdeisit /Search Find); ak nebeží, D-Bus ho spustí na pozadí.
// Položky nesú skutočnú adresu file:// (UDS_URL), takže otvorenie, kopírovanie,
// premenovanie či kôš robí Dolphin priamo nad skutočnými súbormi.

#include <KIO/WorkerBase>
#include <KLocalizedString>

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QFileInfo>
#include <QUrl>
#include <QUrlQuery>

#include <sys/stat.h>

class KIOPluginForMetaData : public QObject
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.kde.kio.worker.kdeisit" FILE "kdeisit.json")
};

namespace {

struct Search {
    QString query;
    QString folder;
};

Search parseUrl(const QUrl &url)
{
    const QUrlQuery q(url);
    Search s;
    s.query = q.hasQueryItem(QStringLiteral("q")) ? q.queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded)
                                                  : url.path(QUrl::FullyDecoded);
    while (s.query.startsWith(QLatin1Char('/')))
        s.query.remove(0, 1);
    s.folder = q.queryItemValue(QStringLiteral("folder"), QUrl::FullyDecoded);
    return s;
}

} // namespace

class KdeIsItWorker : public KIO::WorkerBase
{
public:
    KdeIsItWorker(const QByteArray &pool, const QByteArray &app)
        : KIO::WorkerBase("kdeisit", pool, app)
    {
    }

    KIO::WorkerResult stat(const QUrl &url) override
    {
        // samotná adresa hľadania je „priečinok“ s výsledkami
        const Search s = parseUrl(url);
        KIO::UDSEntry e;
        e.reserve(5);
        e.fastInsert(KIO::UDSEntry::UDS_NAME, QStringLiteral("."));
        e.fastInsert(KIO::UDSEntry::UDS_DISPLAY_NAME, displayName(s));
        e.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, S_IFDIR);
        e.fastInsert(KIO::UDSEntry::UDS_ACCESS, 0500);
        e.fastInsert(KIO::UDSEntry::UDS_ICON_NAME, QStringLiteral("system-search"));
        statEntry(e);
        return KIO::WorkerResult::pass();
    }

    KIO::WorkerResult listDir(const QUrl &url) override
    {
        const Search s = parseUrl(url);
        if (s.query.trimmed().isEmpty() && s.folder.isEmpty()) {
            // prázdny dotaz nad celým diskom by vrátil celý index
            return KIO::WorkerResult::pass();
        }

        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("sk.martinsky.kdeisit"),
                                                           QStringLiteral("/Search"),
                                                           QStringLiteral("sk.martinsky.kdeisit.Search"),
                                                           QStringLiteral("Find"));
        call << s.query << s.folder << uint(MaxResults);
        // prvé spustenie KdeIsIt načíta index (desatiny sekundy) — rezerva na pomalý disk
        const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 30000);
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 4) {
            return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED,
                                           i18nc("@info", "KdeIsIt could not be reached. Start KdeIsIt and try again.\n%1", reply.errorMessage()));
        }

        const QStringList paths = reply.arguments().at(0).toStringList();
        const auto sizes = qdbus_cast<QList<qlonglong>>(reply.arguments().at(1));
        const auto mtimes = qdbus_cast<QList<qlonglong>>(reply.arguments().at(2));
        const auto folders = qdbus_cast<QList<bool>>(reply.arguments().at(3));
        if (sizes.size() != paths.size() || mtimes.size() != paths.size() || folders.size() != paths.size())
            return KIO::WorkerResult::fail(KIO::ERR_WORKER_DEFINED, i18nc("@info", "KdeIsIt returned an invalid answer."));

        totalSize(paths.size());
        KIO::UDSEntryList batch;
        batch.reserve(200);
        for (int i = 0; i < paths.size(); ++i) {
            batch.append(entryFor(paths.at(i), sizes.at(i), mtimes.at(i), folders.at(i)));
            if (batch.size() == 200) {
                listEntries(batch);
                batch.clear();
            }
        }
        listEntries(batch);
        return KIO::WorkerResult::pass();
    }

private:
    static constexpr uint MaxResults = 10000;

    static QString displayName(const Search &s)
    {
        if (s.folder.isEmpty())
            return i18nc("@title search results", "Search: %1", s.query);
        return i18nc("@title search results, query and folder", "Search: %1 in %2", s.query, QFileInfo(s.folder).fileName());
    }

    static KIO::UDSEntry entryFor(const QString &path, qlonglong size, qlonglong mtime, bool isFolder)
    {
        KIO::UDSEntry e;
        e.reserve(10);
        const QUrl fileUrl = QUrl::fromLocalFile(path);
        // UDS_NAME musí byť v rámci výpisu jedinečné — celá cesta bez lomiek
        e.fastInsert(KIO::UDSEntry::UDS_NAME, QString::fromLatin1(QUrl::toPercentEncoding(path)));
        e.fastInsert(KIO::UDSEntry::UDS_DISPLAY_NAME, QFileInfo(path).fileName());
        e.fastInsert(KIO::UDSEntry::UDS_URL, fileUrl.toString());
        e.fastInsert(KIO::UDSEntry::UDS_TARGET_URL, fileUrl.toString());
        e.fastInsert(KIO::UDSEntry::UDS_LOCAL_PATH, path);
        e.fastInsert(KIO::UDSEntry::UDS_SIZE, size);
        e.fastInsert(KIO::UDSEntry::UDS_MODIFICATION_TIME, mtime);

        struct stat st;
        if (::lstat(QFile::encodeName(path).constData(), &st) == 0) {
            e.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, st.st_mode & S_IFMT);
            e.fastInsert(KIO::UDSEntry::UDS_ACCESS, st.st_mode & 07777);
            e.fastInsert(KIO::UDSEntry::UDS_ACCESS_TIME, st.st_atime);
        } else {
            // súbor medzičasom zmizol — ukázať podľa indexu
            e.fastInsert(KIO::UDSEntry::UDS_FILE_TYPE, isFolder ? S_IFDIR : S_IFREG);
            e.fastInsert(KIO::UDSEntry::UDS_ACCESS, isFolder ? 0700 : 0600);
        }
        if (isFolder)
            e.fastInsert(KIO::UDSEntry::UDS_MIME_TYPE, QStringLiteral("inode/directory"));
        return e;
    }
};

extern "C" Q_DECL_EXPORT int kdemain(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("kio_kdeisit"));
    if (argc != 4) {
        fprintf(stderr, "Usage: kio_kdeisit protocol domain-socket1 domain-socket2\n");
        return -1;
    }
    qDBusRegisterMetaType<QList<qlonglong>>();
    qDBusRegisterMetaType<QList<bool>>();
    KdeIsItWorker worker(argv[2], argv[3]);
    worker.dispatchLoop();
    return 0;
}

#include "kdeisitworker.moc"

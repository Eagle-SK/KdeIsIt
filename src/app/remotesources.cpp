// SPDX-License-Identifier: GPL-2.0-or-later
#include "remotesources.h"

#include <KConfigGroup>
#include <KSandbox>
#include <KSharedConfig>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QStandardPaths>

using namespace KdeIsIt;

// diagnostika: QT_LOGGING_RULES="kdeisit.remote.debug=true" kdeisit
Q_LOGGING_CATEGORY(KDEISIT_REMOTE, "kdeisit.remote", QtWarningMsg)

namespace {

struct Mount {
    QString source;     // eagle@host:/cesta, //server/share, systemd-1 …
    QString mountPoint;
    QString type;
    QString options;
};

// fstab aj mountinfo kódujú medzeru a podobné znaky ako \040
QString unescape(const QByteArray &field)
{
    QByteArray out;
    for (int i = 0; i < field.size(); ++i) {
        if (field[i] == '\\' && i + 3 < field.size()) {
            bool ok = false;
            const int c = field.mid(i + 1, 3).toInt(&ok, 8);
            if (ok) {
                out += char(c);
                i += 3;
                continue;
            }
        }
        out += field[i];
    }
    return QString::fromUtf8(out);
}

QList<QByteArray> fields(const QByteArray &line)
{
    QList<QByteArray> f;
    for (const QByteArray &p : line.simplified().split(' '))
        if (!p.isEmpty())
            f << p;
    return f;
}

QList<Mount> readFstab()
{
    QList<Mount> mounts;
    // vo Flatpaku je /etc z runtimu; fstab hostiteľa je v /run/host/etc (len s právom host-etc)
    QFile f(KSandbox::isFlatpak() ? QStringLiteral("/run/host/etc/fstab") : QStringLiteral("/etc/fstab"));
    if (!f.open(QIODevice::ReadOnly))
        return mounts;
    for (const QByteArray &line : f.readAll().split('\n')) {
        const QList<QByteArray> p = fields(line);
        if (p.size() < 3 || p[0].startsWith('#'))
            continue;
        mounts << Mount{unescape(p[0]), unescape(p[1]), QString::fromUtf8(p[2]), p.size() > 3 ? QString::fromUtf8(p[3]) : QString()};
    }
    return mounts;
}

// Práve pripojené disky. Čítanie /proc/self/mountinfo automount neprebudí.
QList<Mount> readMountinfo()
{
    QList<Mount> mounts;
    QFile f(QStringLiteral("/proc/self/mountinfo"));
    if (!f.open(QIODevice::ReadOnly))
        return mounts;
    // súbory v /proc majú veľkosť 0 → čítať naraz
    for (const QByteArray &line : f.readAll().split('\n')) {
        const QList<QByteArray> p = fields(line);
        const qsizetype dash = p.indexOf("-");
        if (dash < 5 || dash + 2 >= p.size())
            continue;
        mounts << Mount{unescape(p[dash + 2]), unescape(p[4]), QString::fromUtf8(p[dash + 1]), QString::fromUtf8(p[5])};
    }
    return mounts;
}

bool isSshfs(const Mount &m)
{
    return m.type == QLatin1String("fuse.sshfs") || m.source.startsWith(QLatin1String("sshfs#"));
}

// Disk je pripojený, ak najbližší bod pripojenia nad cestou nie je autofs (nepripojený automount)
bool isMounted(const QString &path, const QList<Mount> &mounted)
{
    const Mount *best = nullptr;
    for (const Mount &m : mounted) {
        const bool under = path == m.mountPoint || m.mountPoint == QLatin1String("/")
            || path.startsWith(m.mountPoint + QLatin1Char('/'));
        if (under && (!best || m.mountPoint.size() >= best->mountPoint.size()))
            best = &m;
    }
    return best && best->type != QLatin1String("autofs");
}

QString cacheDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/kdeisit");
}

QString cacheName(const QString &key)
{
    return QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

// Súbor sa zmenil (rsync -t zachová čas zo servera, takže nezmenený súbor má rovnaký čas a veľkosť)
QPair<qint64, qint64> stamp(const QString &file)
{
    const QFileInfo fi(file);
    return {fi.exists() ? fi.lastModified().toSecsSinceEpoch() : -1, fi.exists() ? fi.size() : -1};
}

} // namespace

RemoteSources::RemoteSources(QObject *parent)
    : QObject(parent)
{
    const KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Remote"));
    m_serverIndex = g.readEntry("ServerIndex", QStringLiteral("/var/lib/kdeisit/%u/index.db"));
    m_crawlInterval = qMax(300, g.readEntry("CrawlInterval", 3600));
    m_fetchTimer.setInterval(qMax(60, g.readEntry("Interval", 300)) * 1000);
    connect(&m_fetchTimer, &QTimer::timeout, this, &RemoteSources::fetchAll);
    m_crawlTimer.setInterval(5 * 60 * 1000); // len kontrola, či niektorý disk nie je na rade
    connect(&m_crawlTimer, &QTimer::timeout, this, &RemoteSources::crawlDue);

    if (!g.readEntry("Enabled", true))
        return;

    QDir().mkpath(cacheDir());
    detectServers();

    for (const QString &raw : g.readEntry("CrawlPaths", QStringList{})) {
        const QString path = QDir::cleanPath(raw);
        if (path.isEmpty() || !QDir::isAbsolutePath(path))
            continue;
        const QString file = cacheDir() + QStringLiteral("/crawl-") + cacheName(path) + QStringLiteral(".db");
        m_crawls << Crawl{path, file};
        m_imports << ImportedSource{path, file, path};
    }
}

RemoteSources::~RemoteSources()
{
    for (Server &s : m_servers) {
        if (s.process) {
            s.process->terminate(); // rsync po sebe uprace dočasný súbor
            s.process->waitForFinished(2000);
        }
    }
}

QList<ImportedSource> RemoteSources::imports() const
{
    return m_imports;
}

void RemoteSources::detectServers()
{
    QList<Mount> sshfs;
    for (const Mount &m : readFstab())
        if (isSshfs(m))
            sshfs << m;
    for (const Mount &m : readMountinfo()) // pripojené ručne, mimo fstab
        if (isSshfs(m) && std::none_of(sshfs.cbegin(), sshfs.cend(), [&](const Mount &f) { return f.mountPoint == m.mountPoint; }))
            sshfs << m;

    for (const Mount &m : std::as_const(sshfs)) {
        QString source = m.source;
        if (source.startsWith(QLatin1String("sshfs#")))
            source = source.mid(6);
        const qsizetype colon = source.indexOf(QLatin1Char(':'));
        if (colon <= 0)
            continue;
        const QString target = source.left(colon);
        QString remotePath = source.mid(colon + 1);
        if (remotePath.isEmpty() || !remotePath.startsWith(QLatin1Char('/')))
            continue; // relatívne k domovskému priečinku na serveri — cesta v indexe sa nedá určiť
        remotePath = QDir::cleanPath(remotePath);

        // prihlásenie ako sshfs: port=N a voľby ssh (IdentityFile=…, píšu sa s veľkým písmenom)
        QStringList sshArgs;
        for (const QString &opt : m.options.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            if (opt.startsWith(QLatin1String("port=")))
                sshArgs << QStringLiteral("-p") << opt.mid(5);
            else if (opt.contains(QLatin1Char('=')) && opt.at(0).isUpper())
                sshArgs << QStringLiteral("-o") << opt;
        }

        const QString key = target + QLatin1Char(' ') + sshArgs.join(QLatin1Char(' '));
        auto it = std::find_if(m_servers.begin(), m_servers.end(), [&](const Server &s) {
            return s.target + QLatin1Char(' ') + s.sshArgs.join(QLatin1Char(' ')) == key;
        });
        if (it == m_servers.end()) {
            m_servers.append(Server{target, sshArgs, cacheDir() + QStringLiteral("/server-") + cacheName(key) + QStringLiteral(".db"), {}, nullptr});
            it = std::prev(m_servers.end());
        }
        const QString local = QDir::cleanPath(m.mountPoint);
        it->mountPoints << local;
        m_imports << ImportedSource{local, it->cacheFile, remotePath};
        qCDebug(KDEISIT_REMOTE) << "sshfs" << local << "←" << target << remotePath;
    }
}

void RemoteSources::start(Database *db)
{
    m_db = db;
    if (!m_servers.isEmpty()) {
        // až po prvom skene pri štarte: dovtedy importovaný zdroj v indexe ešte nemusí byť
        // (nový zdroj, prvé spustenie) a jeho obnova by zlyhala — stiahnutý index by sa ukázal
        // až pri ďalšej zmene na serveri
        connect(db, &Database::scanFinished, this, [this] {
            fetchAll();
            m_fetchTimer.start();
        }, Qt::SingleShotConnection);
    }
    if (!m_crawls.isEmpty()) {
        QTimer::singleShot(60 * 1000, this, &RemoteSources::crawlDue);
        m_crawlTimer.start();
    }
}

void RemoteSources::fetchAll()
{
    for (Server &s : m_servers)
        fetch(s);
}

void RemoteSources::fetch(Server &server)
{
    if (server.process)
        return; // predchádzajúce sťahovanie ešte beží

    // -t zachová čas zo servera: nezmenený index sa neprenáša, zmenený sa prenesie po rozdieloch
    QStringList ssh{QStringLiteral("ssh"), QStringLiteral("-o"), QStringLiteral("BatchMode=yes"), QStringLiteral("-o"), QStringLiteral("ConnectTimeout=10")};
    ssh << server.sshArgs;
    // rsync delí príkaz -e na medzerách a rešpektuje úvodzovky (nie spätné lomky)
    for (QString &a : ssh)
        a = QLatin1Char('"') + a + QLatin1Char('"');

    // index sa vytvára pre každého používateľa servera zvlášť (kdeisit-server@meno): %u = meno zo sshfs
    const qsizetype at = server.target.indexOf(QLatin1Char('@'));
    QString remoteIndex = m_serverIndex;
    remoteIndex.replace(QLatin1String("%u"), at > 0 ? server.target.left(at) : qEnvironmentVariable("USER"));

    const QString file = server.cacheFile;
    const QStringList mountPoints = server.mountPoints;
    const auto before = stamp(file);
    auto *p = new QProcess(this);
    server.process = p;
    const QString target = server.target;
    connect(p, &QProcess::finished, this, [this, p, file, mountPoints, before, target](int code, QProcess::ExitStatus status) {
        for (Server &s : m_servers)
            if (s.process == p)
                s.process = nullptr;
        p->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            // server bez kdeisit-server alebo nedostupný — ostáva posledný stiahnutý index
            qCDebug(KDEISIT_REMOTE) << "fetch failed" << target << code << p->readAllStandardError().trimmed();
            return;
        }
        if (stamp(file) == before)
            return;
        qCDebug(KDEISIT_REMOTE) << "index updated" << target;
        for (const QString &path : mountPoints)
            m_db->rescanPath(path);
    });
    p->start(QStringLiteral("rsync"),
             {QStringLiteral("-zt"), QStringLiteral("--timeout=120"), QStringLiteral("-e"), ssh.join(QLatin1Char(' ')),
              server.target + QLatin1Char(':') + remoteIndex, file});
}

void RemoteSources::crawlDue()
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const QList<Mount> mounted = readMountinfo();
    for (const Crawl &c : std::as_const(m_crawls)) {
        const QFileInfo fi(c.cacheFile);
        if (fi.exists() && now - fi.lastModified().toSecsSinceEpoch() < m_crawlInterval)
            continue;
        if (!isMounted(c.path, mounted)) {
            qCDebug(KDEISIT_REMOTE) << "not mounted, skipped" << c.path;
            continue;
        }
        if (!m_crawlQueue.contains(c.path))
            m_crawlQueue << c.path;
    }
    if (!m_crawler)
        crawlNext();
}

void RemoteSources::crawlNext()
{
    if (m_crawlQueue.isEmpty())
        return;
    const QString path = m_crawlQueue.takeFirst();
    const auto c = std::find_if(m_crawls.cbegin(), m_crawls.cend(), [&](const Crawl &x) { return x.path == path; });
    if (c == m_crawls.cend())
        return crawlNext();

    // vlastný engine len na prechod disku do súboru; hlavný index ho potom načíta ako import
    DatabaseOptions o;
    o.databaseFile = c->cacheFile;
    o.includes = {path};
    o.oneFileSystem = true;
    m_crawler = std::make_unique<Database>(o);
    qCDebug(KDEISIT_REMOTE) << "crawl" << path;
    connect(m_crawler.get(), &Database::scanFinished, this, [this, path](quint32 files, quint32 folders) {
        qCDebug(KDEISIT_REMOTE) << "crawl finished" << path << files + folders;
        // zánik objektu uloží index a počká na vlákno enginu; nie priamo v jeho signáli
        QTimer::singleShot(0, this, [this, path] {
            m_crawler.reset();
            m_db->rescanPath(path);
            crawlNext();
        });
    });
    m_crawler->scan();
}

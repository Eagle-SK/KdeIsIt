// SPDX-License-Identifier: GPL-2.0-or-later
// kdeisit-cli — skúšobný a merací nástroj nad jadrom (krok 1 plánu).
//
//   kdeisit-cli scan   [PRIEČINOK…]   vytvorí index a uloží ho
//   kdeisit-cli search DOTAZ          načíta index a vyhľadá
//   kdeisit-cli watch  [PRIEČINOK…]   index + sledovanie zmien naživo, vypisuje zmeny
//   kdeisit-cli stress [PRIEČINOK…]   ako okno: načíta, obnoví na pozadí a hľadá každých 100 ms
//                                      (meria, či hľadanie počas obnovy nečaká)
//   --import 'miestna cesta|súbor indexu|priečinok v ňom'  pridá importovaný zdroj (vzdialený disk)

#include "database.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>

#include <csignal>

using namespace KdeIsIt;

namespace {

QTextStream out(stdout);
QTextStream err(stderr);

QString rss()
{
    QFile f(QStringLiteral("/proc/self/status"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    // súbory v /proc majú veľkosť 0 → atEnd() nefunguje, čítať naraz
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith("VmRSS:"))
            return QString::fromLatin1(line.mid(6).trimmed());
    }
    return {};
}

QString ms(const QElapsedTimer &t)
{
    return QStringLiteral("%1 ms").arg(double(t.nsecsElapsed()) / 1e6, 0, 'f', 1);
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("kdeisit"));
    QCoreApplication::setApplicationVersion(QStringLiteral(KDEISIT_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("KdeIsIt — bleskové vyhľadávanie súborov podľa názvu (skúšobný nástroj)"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("príkaz"), QStringLiteral("scan | search | watch"));
    parser.addPositionalArgument(QStringLiteral("argumenty"), QStringLiteral("priečinky (scan, watch) alebo dotaz (search)"));

    const QString defaultDb = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/kdeisit/kdeisit.db");
    QCommandLineOption dbOpt(QStringLiteral("db"), QStringLiteral("Súbor indexu."), QStringLiteral("súbor"), defaultDb);
    QCommandLineOption excludeOpt({QStringLiteral("x"), QStringLiteral("exclude")},
                                  QStringLiteral("Vynechať mená zodpovedajúce vzoru (opakovateľné)."),
                                  QStringLiteral("vzor"));
    QCommandLineOption hiddenOpt(QStringLiteral("no-hidden"), QStringLiteral("Vynechať skryté súbory a priečinky."));
    QCommandLineOption crossOpt(QStringLiteral("cross-fs"), QStringLiteral("Vstupovať aj do iných pripojených diskov (pozor na sshfs)."));
    QCommandLineOption limitOpt({QStringLiteral("n"), QStringLiteral("limit")}, QStringLiteral("Koľko výsledkov vypísať."), QStringLiteral("počet"), QStringLiteral("20"));
    QCommandLineOption repeatOpt(QStringLiteral("repeat"), QStringLiteral("Zopakovať hľadanie N-krát (meranie)."), QStringLiteral("N"), QStringLiteral("1"));
    QCommandLineOption pathOpt({QStringLiteral("p"), QStringLiteral("path")}, QStringLiteral("Hľadať aj v ceste, nie len v názve."));
    QCommandLineOption regexOpt({QStringLiteral("r"), QStringLiteral("regex")}, QStringLiteral("Dotaz je regulárny výraz."));
    QCommandLineOption sortOpt(QStringLiteral("sort"), QStringLiteral("Triedenie: name, path, size, modified."), QStringLiteral("podľa"), QStringLiteral("name"));
    QCommandLineOption descOpt(QStringLiteral("desc"), QStringLiteral("Zostupne."));
    QCommandLineOption importOpt(QStringLiteral("import"),
                                 QStringLiteral("Importovaný zdroj 'miestna cesta|súbor indexu|priečinok v ňom' (opakovateľné)."),
                                 QStringLiteral("zdroj"));
    parser.addOptions({dbOpt, excludeOpt, hiddenOpt, crossOpt, limitOpt, repeatOpt, pathOpt, regexOpt, sortOpt, descOpt, importOpt});
    parser.process(app);

    const QStringList args = parser.positionalArguments();
    if (args.isEmpty()) {
        parser.showHelp(1);
    }
    const QString command = args.first();
    const QStringList rest = args.mid(1);

    DatabaseOptions opts;
    opts.databaseFile = parser.value(dbOpt);
    opts.excludePatterns = parser.values(excludeOpt);
    opts.excludeHidden = parser.isSet(hiddenOpt);
    opts.oneFileSystem = !parser.isSet(crossOpt);
    const bool stress = command == QLatin1String("stress");
    opts.monitor = command == QLatin1String("watch") || stress;
    opts.scanAfterLoad = stress;
    for (const QString &spec : parser.values(importOpt)) {
        const QStringList parts = spec.split(QLatin1Char('|'));
        if (parts.size() != 3) {
            err << "Zlý --import: " << spec << Qt::endl;
            return 1;
        }
        opts.imports.append({parts[0], parts[1], parts[2]});
    }
    if (command != QLatin1String("search")) {
        for (const QString &p : rest)
            opts.includes << QDir(p).absolutePath();
        if (opts.includes.isEmpty() && opts.imports.isEmpty())
            opts.includes << QDir::homePath();
    }
    QDir().mkpath(QFileInfo(opts.databaseFile).absolutePath());

    auto *db = new Database(opts, &app);
    QElapsedTimer timer;

    std::signal(SIGINT, [](int) { QCoreApplication::quit(); });
    std::signal(SIGTERM, [](int) { QCoreApplication::quit(); });

    if (command == QLatin1String("scan") || command == QLatin1String("watch")) {
        QObject::connect(db, &Database::scanFinished, &app, [&](quint32 files, quint32 folders) {
            out << "Index hotový: " << files << " súborov, " << folders << " priečinkov za " << ms(timer)
                << ", pamäť " << rss() << Qt::endl;
            db->save();
            if (command == QLatin1String("scan")) {
                // uloženie beží v jadre asynchrónne; zánik objektu ho dokončí
                QTimer::singleShot(0, &app, &QCoreApplication::quit);
            } else {
                out << "Sledujem zmeny (Ctrl+C ukončí)…" << Qt::endl;
            }
        });
        QObject::connect(db, &Database::changed, &app, [&](quint32 files, quint32 folders) {
            out << QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz")) << "  zmena → " << files << " súborov, "
                << folders << " priečinkov" << Qt::endl;
        });
        out << "Indexujem: " << opts.includes.join(QStringLiteral(", ")) << Qt::endl;
        timer.start();
        db->scan();
    } else if (stress) {
        QElapsedTimer clock;
        clock.start();
        auto stamp = [&] { return QStringLiteral("%1 s").arg(double(clock.elapsed()) / 1000.0, 6, 'f', 2); };
        auto *tick = new QTimer(&app);
        tick->setInterval(100);
        auto pending = std::make_shared<bool>(false);
        auto worst = std::make_shared<qint64>(0);
        QObject::connect(tick, &QTimer::timeout, &app, [&, pending] {
            if (*pending)
                return; // predchádzajúce hľadanie ešte nedobehlo — to je to, čo meriame
            *pending = true;
            timer.start();
            db->search(1, QStringLiteral("a"));
        });
        QObject::connect(db, &Database::searchFinished, &app, [&, pending, worst](quint32, quint32 f, quint32 d, bool) {
            *pending = false;
            const qint64 t = timer.elapsed();
            *worst = qMax(*worst, t);
            if (t > 30)
                out << stamp() << "  hľadanie " << t << " ms (" << f + d << " výsledkov)" << Qt::endl;
        });
        QObject::connect(db, &Database::loadFinished, &app, [&](quint32 f, quint32 d) {
            out << stamp() << "  načítané " << f + d << Qt::endl;
            tick->start();
        });
        QObject::connect(db, &Database::scanStarted, &app, [&] { out << stamp() << "  obnova začala" << Qt::endl; });
        QObject::connect(db, &Database::progress, &app, [&](const QString &m) { out << stamp() << "  " << m << Qt::endl; });
        QObject::connect(db, &Database::scanFinished, &app, [&, worst](quint32 f, quint32 d) {
            out << stamp() << "  obnova hotová " << f + d << "; najhoršie hľadanie zatiaľ " << *worst << " ms" << Qt::endl;
            QTimer::singleShot(3000, &app, &QCoreApplication::quit);
        });
        db->load();
    } else if (command == QLatin1String("search")) {
        if (rest.isEmpty()) {
            err << "Chýba dotaz." << Qt::endl;
            return 1;
        }
        const QString query = rest.join(QLatin1Char(' '));
        const int limit = parser.value(limitOpt).toInt();
        const int repeat = qMax(1, parser.value(repeatOpt).toInt());
        SearchFlags flags;
        if (parser.isSet(pathOpt))
            flags |= SearchFlag::SearchInPath;
        if (parser.isSet(regexOpt))
            flags |= SearchFlag::Regex;

        const QString sortName = parser.value(sortOpt);
        const SortBy sortBy = sortName == QLatin1String("path") ? SortBy::Path
            : sortName == QLatin1String("size")                 ? SortBy::Size
            : sortName == QLatin1String("modified")             ? SortBy::Modified
                                                                : SortBy::Name;
        const Qt::SortOrder order = parser.isSet(descOpt) ? Qt::DescendingOrder : Qt::AscendingOrder;
        auto runs = std::make_shared<int>(0);
        auto total = std::make_shared<qint64>(0);

        QObject::connect(db, &Database::loadFinished, &app, [&, flags, query, sortBy, order](quint32 files, quint32 folders) {
            out << "Index načítaný: " << files << " súborov, " << folders << " priečinkov za " << ms(timer)
                << ", pamäť " << rss() << Qt::endl;
            if (files + folders == 0) {
                err << "Index je prázdny — najprv spusti: kdeisit-cli scan [priečinok]" << Qt::endl;
                QCoreApplication::exit(1);
                return;
            }
            timer.start();
            db->search(1, query, flags, sortBy, order);
        });
        QObject::connect(db, &Database::searchFinished, &app,
                         [&, flags, query, limit, repeat, runs, total, sortBy, order](quint32 view, quint32 files, quint32 folders, bool) {
            *total += timer.nsecsElapsed();
            if (++*runs < repeat) {
                timer.start();
                db->search(1, query, flags, sortBy, order);
                return;
            }
            const quint32 count = files + folders;
            for (quint32 i = 0; i < count && int(i) < limit; ++i) {
                if (auto e = db->entryAt(view, i))
                    out << (e->isFolder ? "d  " : "   ") << e->fullPath() << "  [" << e->size << " B, "
                        << e->modified.toString(Qt::ISODate) << "]\n";
            }
            if (int(count) > limit)
                out << "… a ďalších " << (count - quint32(limit)) << '\n';
            out << "Nájdené: " << files << " súborov, " << folders << " priečinkov; hľadanie "
                << QString::number(double(*total) / repeat / 1e6, 'f', 2) << " ms"
                << (repeat > 1 ? QStringLiteral(" (priemer z %1)").arg(repeat) : QString()) << Qt::endl;
            QCoreApplication::quit();
        });
        timer.start();
        db->load();
    } else {
        err << "Neznámy príkaz: " << command << Qt::endl;
        parser.showHelp(1);
    }

    const int rc = app.exec();
    delete db; // uloží index (scan/watch) a ukončí vlákna jadra
    return rc;
}

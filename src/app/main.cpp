// SPDX-License-Identifier: GPL-2.0-or-later
#include "mainwindow.h"

#include <KAboutData>
#include <KDBusService>
#include <KLocalizedString>

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("kdeisit");

    KAboutData about(QStringLiteral("kdeisit"),
                     i18nc("@title", "KdeIsIt"),
                     QStringLiteral(KDEISIT_VERSION),
                     i18nc("@info", "Lightning-fast file search by name"),
                     KAboutLicense::GPL_V2,
                     i18nc("@info:credit", "© 2026 Jozef Martinský"));
    about.addAuthor(QStringLiteral("Jozef Martinský"), QString(), QStringLiteral("martinsky@speedex.sk"));
    about.addCredit(QStringLiteral("Christian Boxdörfer"),
                    i18nc("@info:credit", "Author of FSearch, which the search engine was forked from"),
                    QString(),
                    QStringLiteral("https://github.com/cboxdoerfer/fsearch"));
    about.setDesktopFileName(QStringLiteral("sk.speedex.kdeisit"));
    about.setOrganizationDomain("speedex.sk"); // D-Bus meno sk.speedex.kdeisit
    KAboutData::setApplicationData(about);
    // vlastná ikona; system-search, keď beží nenainštalovaný z adresára zostavenia
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("sk.speedex.kdeisit"), QIcon::fromTheme(QStringLiteral("system-search"))));

    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    const QCommandLineOption folderOpt(QStringLiteral("folder"), i18nc("@info:shell", "Search only in this folder and its subfolders."), QStringLiteral("path"));
    const QCommandLineOption backgroundOpt(QStringLiteral("background"), i18nc("@info:shell", "Start without a window, only to answer searches from other programs."));
    parser.addOption(folderOpt);
    parser.addOption(backgroundOpt);
    parser.addPositionalArgument(QStringLiteral("text"), i18nc("@info:shell", "Text to search for right after start."), QStringLiteral("[text…]"));
    parser.process(app);
    about.processCommandLine(&parser);

    // jedna inštancia: druhé spustenie len vyvolá existujúce okno
    KDBusService service(KDBusService::Unique);

    auto *window = new MainWindow;
    auto apply = [window, folderOpt](QCommandLineParser &p) {
        if (p.isSet(folderOpt))
            window->setFolder(p.value(folderOpt));
        if (!p.positionalArguments().isEmpty())
            window->setQuery(p.positionalArguments().join(QLatin1Char(' ')));
    };
    QObject::connect(&service, &KDBusService::activateRequested, window, [window, apply, folderOpt, backgroundOpt](const QStringList &arguments, const QString &) {
        QCommandLineParser p;
        p.addOption(folderOpt);
        p.addOption(backgroundOpt);
        p.addPositionalArgument(QStringLiteral("text"), QString());
        p.parse(arguments);
        if (p.isSet(backgroundOpt))
            return; // len D-Bus aktivácia, okno neukazovať
        window->activateSearch();
        apply(p);
    });
    apply(parser);
    // --background: spustené kvôli hľadaniu z Dolphinu — okno sa ukáže až na požiadanie
    if (!parser.isSet(backgroundOpt))
        window->show();
    // vývojárska pomôcka na snímky do README bez prepínania okien:
    // KDEISIT_SCREENSHOT=subor.png QT_QPA_PLATFORM=offscreen kdeisit text
    if (const QByteArray shot = qgetenv("KDEISIT_SCREENSHOT"); !shot.isEmpty()) {
        QTimer::singleShot(3000, window, [window, shot] {
            window->grab().save(QString::fromLocal8Bit(shot));
            QCoreApplication::quit();
        });
    }
    return app.exec();
}

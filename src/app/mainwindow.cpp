// SPDX-License-Identifier: GPL-2.0-or-later
#include "mainwindow.h"
#include "portal.h"
#include "resultsmodel.h"
#include "remotesources.h"
#include "searchservice.h"

#include <KActionCollection>
#include <KConfigGroup>
#include <KIO/ApplicationLauncherJob>
#include <KIO/DeleteOrTrashJob>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenFileManagerWindowJob>
#include <KIO/OpenUrlJob>
#include <KLocalizedString>
#include <KPropertiesDialog>
#include <KSandbox>
#include <KSharedConfig>
#include <KSqueezedTextLabel>
#include <KStandardAction>
#include <KToolBar>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLoggingCategory>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStatusBar>
#include <QToolButton>
#include <QTreeView>
#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace KdeIsIt;

// diagnostika: QT_LOGGING_RULES="kdeisit.app.debug=true" kdeisit
Q_LOGGING_CATEGORY(KDEISIT_APP, "kdeisit.app", QtWarningMsg)

namespace {

DatabaseOptions optionsFromConfig()
{
    // Nastavenia indexu; okno nastavení pribudne v kroku 4 plánu.
    const KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("Index"));
    DatabaseOptions o;
    o.databaseFile = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/kdeisit/kdeisit.db");
    o.includes = g.readEntry("Includes", QStringList{QDir::homePath()});
    o.excludePatterns = g.readEntry("ExcludePatterns", QStringList{});
    o.excludeHidden = g.readEntry("ExcludeHidden", false);
    o.oneFileSystem = g.readEntry("OneFileSystem", true); // sshfs/autofs sa neprechádzajú
    o.monitor = g.readEntry("Monitor", true);
    o.scanAfterLoad = true; // pri štarte index na pozadí obnoviť; hľadá sa hneď v uloženom
    return o;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : KXmlGuiWindow(parent)
{
    // vzdialené disky (sshfs, SMB…) — obsah zo súborov indexu, disk sa neprechádza (PLAN §2)
    m_remote = new RemoteSources(this);
    DatabaseOptions opts = optionsFromConfig();
    opts.imports = m_remote->imports();
    QDir().mkpath(QFileInfo(opts.databaseFile).absolutePath());
    m_db = new Database(opts, this);
    m_model = new ResultsModel(m_db, MainView, this);
    m_service = new SearchService(m_db, this);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_search = new QLineEdit(central);
    m_search->setPlaceholderText(i18nc("@info:placeholder", "Type part of a file or folder name…"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    auto *searchBox = new QWidget(central);
    auto *searchLayout = new QVBoxLayout(searchBox);
    searchLayout->addWidget(m_search);

    // lišta „Hľadá sa len v priečinku …“ (pravý klik v Dolphine, kdeisit --folder)
    m_folderBar = new QWidget(searchBox);
    auto *folderLayout = new QHBoxLayout(m_folderBar);
    folderLayout->setContentsMargins(0, 0, 0, 0);
    auto *folderIcon = new QLabel(m_folderBar);
    folderIcon->setPixmap(QIcon::fromTheme(QStringLiteral("folder")).pixmap(16, 16));
    m_folderLabel = new KSqueezedTextLabel(m_folderBar); // dlhá cesta sa skráti v strede
    auto *folderClear = new QToolButton(m_folderBar);
    folderClear->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear")));
    folderClear->setAutoRaise(true);
    folderClear->setToolTip(i18nc("@info:tooltip", "Search everywhere again, not only in this folder."));
    connect(folderClear, &QToolButton::clicked, this, [this] { setFolder(QString()); });
    folderLayout->addWidget(folderIcon);
    folderLayout->addWidget(m_folderLabel, 1);
    folderLayout->addWidget(folderClear);
    m_folderBar->hide();
    searchLayout->addWidget(m_folderBar);
    layout->addWidget(searchBox);

    m_view = new QTreeView(central);
    m_view->setModel(m_model);
    m_view->setRootIsDecorated(false);
    m_view->setUniformRowHeights(true); // nutné pre milióny riadkov
    m_view->setAllColumnsShowFocus(true);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setDragEnabled(true);
    m_view->setDragDropMode(QAbstractItemView::DragOnly);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setTextElideMode(Qt::ElideMiddle); // pri dlhých cestách je dôležitý začiatok aj koniec
    m_view->installEventFilter(this);
    m_view->header()->setStretchLastSection(false);
    m_view->header()->setSectionResizeMode(ResultsModel::Name, QHeaderView::Interactive);
    m_view->header()->setSectionResizeMode(ResultsModel::Folder, QHeaderView::Stretch);
    m_view->setColumnWidth(ResultsModel::Name, 320);
    m_view->setColumnWidth(ResultsModel::Size, 100);
    m_view->setColumnWidth(ResultsModel::Modified, 150);
    m_view->setSortingEnabled(true);
    m_view->header()->setSortIndicator(ResultsModel::Name, Qt::AscendingOrder);
    layout->addWidget(m_view);

    setCentralWidget(central);

    m_resultLabel = new QLabel(this);
    m_indexLabel = new QLabel(this);
    statusBar()->addWidget(m_resultLabel, 1);
    statusBar()->addPermanentWidget(m_indexLabel);
    setIndexStatus(i18nc("@info:status", "Loading index…"));

    setupActions();
    // predvolená veľkosť pri prvom spustení; potom sa pamätá posledná
    setupGUI(QSize(1200, 750), Keys | StatusBar | Save | Create, QStringLiteral("kdeisitui.rc"));
    setAutoSaveSettings();
    // panel nástrojov sa nepoužíva; skrytý by v okne nechal prázdny pás
    delete toolBar(QStringLiteral("mainToolBar"));

    const KConfigGroup ui(KSharedConfig::openConfig(), QStringLiteral("MainWindow"));
    const QByteArray headerState = ui.readEntry("HeaderState", QByteArray());
    if (!headerState.isEmpty())
        m_view->header()->restoreState(headerState);
    m_sortBy = ResultsModel::sortByForColumn(m_view->header()->sortIndicatorSection());
    m_sortOrder = m_view->header()->sortIndicatorOrder();

    // výsledky pri písaní; krátke oneskorenie zlúči rýchle písanie do jedného hľadania
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(15);
    connect(&m_debounce, &QTimer::timeout, this, &MainWindow::runSearch);
    connect(m_search, &QLineEdit::textChanged, this, [this] { m_debounce.start(); });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        if (m_model->rowCount() > 0) {
            if (!m_view->currentIndex().isValid())
                m_view->setCurrentIndex(m_model->index(0, 0));
            openSelected();
        }
    });

    connect(m_view, &QTreeView::activated, this, &MainWindow::openSelected);
    connect(m_view, &QWidget::customContextMenuRequested, this, &MainWindow::showContextMenu);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWindow::updateFileActions);
    connect(m_model, &QAbstractItemModel::modelReset, this, &MainWindow::updateFileActions);
    connect(m_model, &ResultsModel::sortRequested, this, [this](SortBy by, Qt::SortOrder order) {
        m_sortBy = by;
        m_sortOrder = order;
        if (m_loaded)
            m_db->sort(MainView, by, order);
    });

    connect(m_db, &Database::loadFinished, this, [this](quint32 files, quint32 folders) {
        m_loaded = true;
        m_service->setReady();
        m_indexedFiles = files;
        m_indexedFolders = folders;
        setIndexStatus(i18nc("@info:status", "In the index — files: %1, folders: %2", files, folders));
        runSearch();
    });
    connect(m_db, &Database::scanStarted, this, [this] {
        qCDebug(KDEISIT_APP) << "scanStarted";
        setIndexStatus(i18nc("@info:status", "Updating the index…"));
    });
    connect(m_db, &Database::progress, this, [this](const QString &text) {
        // engine posiela cestu práve prechádzaného priečinka
        setIndexStatus(i18nc("@info:status", "Updating the index: %1", text));
    });
    connect(m_db, &Database::scanFinished, this, [this](quint32 files, quint32 folders) {
        qCDebug(KDEISIT_APP) << "scanFinished" << files + folders;
        m_indexedFiles = files;
        m_indexedFolders = folders;
        setIndexStatus(i18nc("@info:status", "In the index — files: %1, folders: %2", files, folders));
        runSearch();
    });
    connect(m_db, &Database::changed, this, [this](quint32 files, quint32 folders) {
        m_indexedFiles = files;
        m_indexedFolders = folders;
        setIndexStatus(i18nc("@info:status", "In the index — files: %1, folders: %2", files, folders));
    });
    connect(m_db, &Database::searchFinished, this, [this](quint32 view, quint32 files, quint32 folders, bool complete) {
        qCDebug(KDEISIT_APP) << "searchFinished" << m_searchTimer.elapsed() << "ms complete" << complete << files + folders;
        if (view != MainView || !complete)
            return; // prerušené novším dotazom
        m_lastSearchMs = double(m_searchTimer.nsecsElapsed()) / 1e6;
        QElapsedTimer t;
        t.start();
        m_model->reset(files + folders);
        if (files + folders > 0)
            m_view->setCurrentIndex(m_model->index(0, 0));
        m_view->scrollToTop();
        showResultCount(files, folders);
        qCDebug(KDEISIT_APP) << "  model reset" << t.elapsed() << "ms";
    });
    connect(m_db, &Database::sortFinished, this, [this](quint32 view, quint32 files, quint32 folders) {
        if (view == MainView)
            m_model->reset(files + folders);
    });
    connect(m_db, &Database::viewChanged, this, [this](quint32 view, quint32 files, quint32 folders) {
        // zmena na disku počas zobrazenia výsledkov — zachovať polohu v zozname
        if (view != MainView)
            return;
        qCDebug(KDEISIT_APP) << "viewChanged" << files + folders;
        resetKeepingPosition(files + folders);
        showResultCount(files, folders);
    });

    updateFileActions();
    m_db->load();
    m_remote->start(m_db);
    m_search->setFocus();
}

MainWindow::~MainWindow() = default;

bool MainWindow::queryClose()
{
    KConfigGroup ui(KSharedConfig::openConfig(), QStringLiteral("MainWindow"));
    ui.writeEntry("HeaderState", m_view->header()->saveState());
    ui.sync();
    return true;
}

void MainWindow::activateSearch()
{
    show();
    raise();
    activateWindow();
    m_search->setFocus();
    m_search->selectAll();
}

void MainWindow::setQuery(const QString &text)
{
    m_search->setText(text);
    m_search->setFocus();
    m_search->end(false);
}

void MainWindow::setFolder(const QString &folder)
{
    m_folder = folder;
    m_folderBar->setVisible(!folder.isEmpty());
    m_folderLabel->setText(i18nc("@info folder path", "Searching only in %1", folder));
    m_folderLabel->setToolTip(folder);
    runSearch();
    m_search->setFocus();
}

void MainWindow::setupActions()
{
    KActionCollection *ac = actionCollection();

    KStandardAction::quit(qApp, &QCoreApplication::quit, ac);
    KStandardAction::find(this, &MainWindow::activateSearch, ac);

    auto *rescan = ac->addAction(QStringLiteral("rescan"));
    rescan->setText(i18nc("@action", "&Update Index"));
    rescan->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    rescan->setToolTip(i18nc("@info:tooltip", "Walk through all indexed folders again and refresh the index."));
    ac->setDefaultShortcut(rescan, Qt::Key_F5);
    connect(rescan, &QAction::triggered, m_db, &Database::scan);

    auto toggle = [&](const QString &name, const QString &text, const QString &tip, const QKeySequence &key) {
        QAction *a = ac->addAction(name);
        a->setText(text);
        a->setToolTip(tip);
        a->setCheckable(true);
        ac->setDefaultShortcut(a, key);
        connect(a, &QAction::toggled, this, &MainWindow::runSearch);
        return a;
    };
    m_matchCase = toggle(QStringLiteral("match_case"),
                         i18nc("@action", "Match &Case"),
                         i18nc("@info:tooltip", "Distinguish between capital and small letters while searching."),
                         QKeySequence(Qt::ALT | Qt::Key_C));
    m_regex = toggle(QStringLiteral("regex"),
                     i18nc("@action", "&Regular Expression"),
                     i18nc("@info:tooltip", "Treat the search text as a regular expression."),
                     QKeySequence(Qt::ALT | Qt::Key_R));
    m_searchInPath = toggle(QStringLiteral("search_in_path"),
                            i18nc("@action", "Search in &Path"),
                            i18nc("@info:tooltip", "Match the search text against the whole path, not just the name."),
                            QKeySequence(Qt::ALT | Qt::Key_P));

    // Texty i18nd("kio6"/"kconfigwidgets6", …) sú prevzaté z prekladov KDE (90+ jazykov) — musia sa
    // zhodovať písmeno po písmene; ak KDE text zmení, zobrazí sa po anglicky.
    auto fileAction = [&](const QString &name, const QString &text, const QString &icon, const QKeySequence &key, void (MainWindow::*slot)()) {
        QAction *a = ac->addAction(name);
        a->setText(text);
        a->setIcon(QIcon::fromTheme(icon));
        if (!key.isEmpty())
            ac->setDefaultShortcut(a, key);
        // skratky platia len v zozname výsledkov (Ctrl+C v poli hľadania kopíruje text)
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        m_view->addAction(a);
        connect(a, &QAction::triggered, this, slot);
        return a;
    };
    m_openAction = fileAction(QStringLiteral("file_open_selected"), i18nd("kio6", "&Open"), QStringLiteral("document-open"), {}, &MainWindow::openSelected);
    m_openWithAction = fileAction(QStringLiteral("file_open_with"), i18nc("@action", "Open &With…"), QStringLiteral("system-run"), {}, &MainWindow::openWith);
    m_openFolderAction = fileAction(QStringLiteral("file_open_folder"),
                                    i18nd("kio6", "Open Containing Folder"),
                                    QStringLiteral("document-open-folder"),
                                    QKeySequence(Qt::CTRL | Qt::Key_Return),
                                    &MainWindow::openContainingFolder);
    m_copyAction = fileAction(QStringLiteral("file_copy"), i18nd("kconfigwidgets6", "&Copy"), QStringLiteral("edit-copy"), QKeySequence::Copy, &MainWindow::copyFiles);
    m_copyPathAction = fileAction(QStringLiteral("file_copy_path"),
                                  i18nc("@action", "Copy &Location"),
                                  QStringLiteral("edit-copy-path"),
                                  QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C),
                                  &MainWindow::copyPath);
    m_trashAction = fileAction(QStringLiteral("file_trash"), i18nd("kio6", "Move to Trash"), QStringLiteral("user-trash"), QKeySequence::Delete, &MainWindow::moveToTrash);
    m_propertiesAction = fileAction(QStringLiteral("file_properties"),
                                    i18nd("kio6", "Properties"),
                                    QStringLiteral("document-properties"),
                                    QKeySequence(Qt::ALT | Qt::Key_Return),
                                    &MainWindow::showProperties);
}

void MainWindow::runSearch()
{
    if (!m_loaded)
        return;
    SearchFlags flags;
    if (m_matchCase->isChecked())
        flags |= SearchFlag::MatchCase;
    if (m_regex->isChecked())
        flags |= SearchFlag::Regex;
    if (m_searchInPath->isChecked())
        flags |= SearchFlag::SearchInPath;
    qCDebug(KDEISIT_APP) << "search" << m_search->text();
    m_searchTimer.start();
    m_db->search(MainView, SearchService::folderQuery(m_folder, m_search->text()), flags, m_sortBy, m_sortOrder);
}

void MainWindow::showResultCount(quint32 files, quint32 folders)
{
    const QString ms = QLocale().toString(m_lastSearchMs, 'f', 1);
    if (files + folders == 0) {
        m_resultLabel->setText(i18nc("@info:status", "Nothing found."));
    } else {
        m_resultLabel->setText(i18nc("@info:status files, folders, milliseconds", "Found — files: %1, folders: %2 (%3 ms)", files, folders, ms));
    }
}

void MainWindow::setIndexStatus(const QString &text)
{
    m_indexLabel->setText(text);
}

void MainWindow::resetKeepingPosition(quint32 count)
{
    const int scroll = m_view->verticalScrollBar()->value();
    const int current = m_view->currentIndex().row();
    m_model->reset(count);
    if (current >= 0 && current < int(count))
        m_view->setCurrentIndex(m_model->index(current, 0));
    m_view->verticalScrollBar()->setValue(scroll);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (watched == m_search && (key->key() == Qt::Key_Down || key->key() == Qt::Key_PageDown) && m_model->rowCount() > 0) {
            // šípka dole z poľa hľadania → do zoznamu
            m_view->setFocus();
            if (!m_view->currentIndex().isValid())
                m_view->setCurrentIndex(m_model->index(0, 0));
            m_view->selectionModel()->select(m_view->currentIndex(), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            return true;
        }
        if (watched == m_view && key->key() == Qt::Key_Up && m_view->currentIndex().row() == 0) {
            m_search->setFocus();
            return true;
        }
        if (watched == m_view && !key->text().isEmpty() && key->text().at(0).isPrint() && key->modifiers() == Qt::NoModifier) {
            // písanie v zozname pokračuje v poli hľadania
            m_search->setFocus();
            m_search->insert(key->text());
            return true;
        }
    }
    return KXmlGuiWindow::eventFilter(watched, event);
}

QList<QUrl> MainWindow::selectedUrls() const
{
    QModelIndexList rows = m_view->selectionModel()->selectedRows();
    if (rows.isEmpty() && m_view->currentIndex().isValid())
        rows << m_view->currentIndex();
    return m_model->urls(rows);
}

void MainWindow::updateFileActions()
{
    const bool any = m_view->selectionModel()->hasSelection();
    for (QAction *a : {m_openAction, m_openWithAction, m_openFolderAction, m_copyAction, m_copyPathAction, m_trashAction, m_propertiesAction})
        a->setEnabled(any);
}

void MainWindow::showContextMenu(const QPoint &pos)
{
    if (!m_view->indexAt(pos).isValid())
        return;
    QMenu menu(this);
    menu.addAction(m_openAction);
    menu.addAction(m_openWithAction);
    menu.addAction(m_openFolderAction);
    menu.addSeparator();
    menu.addAction(m_copyAction);
    menu.addAction(m_copyPathAction);
    menu.addSeparator();
    menu.addAction(m_trashAction);
    menu.addSeparator();
    menu.addAction(m_propertiesAction);
    menu.exec(m_view->viewport()->mapToGlobal(pos));
}

void MainWindow::openSelected()
{
    for (const QUrl &url : selectedUrls()) {
        auto *job = new KIO::OpenUrlJob(url);
        job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, this));
        job->start();
    }
}

void MainWindow::openWith()
{
    const QList<QUrl> urls = selectedUrls();
    if (urls.isEmpty())
        return;
    // bez zadanej aplikácie zobrazí KDE dialóg „Otvoriť pomocou“
    auto *job = new KIO::ApplicationLauncherJob();
    job->setUrls(urls);
    job->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, this));
    job->start();
}

void MainWindow::openContainingFolder()
{
    const QList<QUrl> urls = selectedUrls();
    if (!urls.isEmpty())
        KIO::highlightInFileManager(urls);
}

void MainWindow::copyPath()
{
    QStringList paths;
    for (const QUrl &url : selectedUrls())
        paths << url.toLocalFile();
    QApplication::clipboard()->setText(paths.join(QLatin1Char('\n')));
}

void MainWindow::copyFiles()
{
    const QList<QUrl> urls = selectedUrls();
    if (urls.isEmpty())
        return;
    auto *mime = new QMimeData;
    mime->setUrls(urls);
    QApplication::clipboard()->setMimeData(mime);
}

void MainWindow::moveToTrash()
{
    const QList<QUrl> urls = selectedUrls();
    if (urls.isEmpty())
        return;
    if (KSandbox::isFlatpak()) {
        // vo Flatpaku cez portál, inak by súbory skončili v koši sandboxu; bez potvrdenia ako
        // predvolene v KDE (kôš sa dá vrátiť)
        QStringList failed;
        for (const QUrl &url : urls)
            if (!Portal::trashFile(url.toLocalFile()))
                failed << url.toLocalFile();
        if (!failed.isEmpty())
            statusBar()->showMessage(i18nc("@info:status", "Could not move to the trash: %1", failed.join(QStringLiteral(", "))), 10000);
        return;
    }
    // potvrdenie podľa nastavení KDE, rovnako ako v Dolphine
    auto *job = new KIO::DeleteOrTrashJob(urls, KIO::AskUserActionInterface::Trash, KIO::AskUserActionInterface::DefaultConfirmation, this);
    job->start();
}

void MainWindow::showProperties()
{
    const QList<QUrl> urls = selectedUrls();
    if (!urls.isEmpty())
        KPropertiesDialog::showDialog(urls, this);
}

// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "database.h"

#include <KXmlGuiWindow>

#include <QElapsedTimer>
#include <QTimer>

class QAction;
class QLabel;
class QLineEdit;
class QTreeView;
class ResultsModel;
class SearchService;
class RemoteSources;
class QToolButton;
class KSqueezedTextLabel;

class MainWindow : public KXmlGuiWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void activateSearch();
    // vloží text do poľa hľadania (spustenie `kdeisit text` alebo z druhej inštancie)
    void setQuery(const QString &text);
    // hľadať len v danom priečinku a jeho podpriečinkoch (prázdne = všade)
    void setFolder(const QString &folder);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool queryClose() override;

private:
    void setupActions();
    void runSearch();
    void updateFileActions();
    void showContextMenu(const QPoint &pos);
    void setIndexStatus(const QString &text);
    void showResultCount(quint32 files, quint32 folders);
    void resetKeepingPosition(quint32 count);

    QList<QUrl> selectedUrls() const;
    void openSelected();
    void openWith();
    void openContainingFolder();
    void copyPath();
    void copyFiles();
    void moveToTrash();
    void showProperties();

    static constexpr quint32 MainView = 1;

    KdeIsIt::Database *m_db = nullptr;
    ResultsModel *m_model = nullptr;
    QLineEdit *m_search = nullptr;
    QTreeView *m_view = nullptr;
    QLabel *m_resultLabel = nullptr;
    QLabel *m_indexLabel = nullptr;
    QWidget *m_folderBar = nullptr;
    KSqueezedTextLabel *m_folderLabel = nullptr;
    SearchService *m_service = nullptr;
    RemoteSources *m_remote = nullptr;
    QString m_folder;

    QAction *m_matchCase = nullptr;
    QAction *m_regex = nullptr;
    QAction *m_searchInPath = nullptr;
    QAction *m_openAction = nullptr;
    QAction *m_openWithAction = nullptr;
    QAction *m_openFolderAction = nullptr;
    QAction *m_copyPathAction = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_trashAction = nullptr;
    QAction *m_propertiesAction = nullptr;

    QTimer m_debounce;
    QElapsedTimer m_searchTimer;
    double m_lastSearchMs = 0; // trvanie posledného hľadania (zmena na disku ho nemení)
    KdeIsIt::SortBy m_sortBy = KdeIsIt::SortBy::Name;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;
    quint32 m_indexedFiles = 0;
    quint32 m_indexedFolders = 0;
    bool m_loaded = false;
};

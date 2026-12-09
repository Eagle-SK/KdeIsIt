// SPDX-License-Identifier: GPL-2.0-or-later
// Tenký Qt obal nad enginom (cez C rozhranie engine_api). Zmena
// upstreamu má zasiahnuť len src/core/.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QStringList>

#include <optional>

struct KisDb;

namespace KdeIsIt {

struct Entry {
    QString name;
    QString path;     // priečinok, v ktorom položka leží
    qint64 size = 0;  // pri priečinku počet položiek podľa enginu
    QDateTime modified;
    bool isFolder = false;

    // Koreň indexu má prázdnu cestu a meno = celá cesta (napr. /home/user)
    QString fullPath() const
    {
        if (path.isEmpty())
            return name;
        return path.endsWith(QLatin1Char('/')) ? path + name : path + QLatin1Char('/') + name;
    }
};

// Zdroj, ktorého obsah sa načíta zo súboru indexu, nie z disku (index zo servera, pomalý
// disk): priečinok sourceRoot v súbore sourceFile sa zobrazí pod miestnou cestou path.
struct ImportedSource {
    QString path;
    QString sourceFile;
    QString sourceRoot;
    bool operator==(const ImportedSource &) const = default;
};

struct DatabaseOptions {
    QString databaseFile;          // kam sa ukladá index
    QStringList includes;          // indexované priečinky
    QStringList excludePatterns;   // zástupné znaky na meno (napr. node_modules, .git)
    bool excludeHidden = false;
    bool oneFileSystem = true;     // nevstupovať do iných pripojených diskov (sshfs, autofs)
    bool monitor = false;          // sledovať zmeny naživo (fanotify / inotify)
    bool scanAfterLoad = false;    // po načítaní indexu ho na pozadí obnoviť
    QList<ImportedSource> imports; // zdroje zo súborov indexu (vzdialené disky)
};

enum class SearchFlag {
    None = 0,
    MatchCase = 1 << 0,
    Regex = 1 << 1,
    SearchInPath = 1 << 2,
    FilesOnly = 1 << 3,
    FoldersOnly = 1 << 4,
};
Q_DECLARE_FLAGS(SearchFlags, SearchFlag)

enum class SortBy { Name, Path, Size, Modified };

class Database : public QObject
{
    Q_OBJECT
public:
    explicit Database(const DatabaseOptions &options, QObject *parent = nullptr);
    ~Database() override;

    // Načíta uložený index zo súboru (asynchrónne → loadFinished).
    void load();
    // Prejde disk podľa nastavení (asynchrónne → scanStarted/scanFinished).
    void scan();
    // Uloží index do súboru (asynchrónne). Pri zániku objektu sa ukladá aj samo.
    void save();
    // Obnoví jeden zdroj podľa cesty (importovaný zdroj sa znova načíta zo svojho súboru).
    void rescanPath(const QString &path);
    // Hľadanie v danom pohľade; výsledok zostáva v jadre, číta sa cez entryAt().
    void search(quint32 viewId, const QString &query, SearchFlags flags = SearchFlag::None,
                SortBy sort = SortBy::Name, Qt::SortOrder order = Qt::AscendingOrder);
    // Preusporiada existujúce výsledky pohľadu (→ sortFinished).
    void sort(quint32 viewId, SortBy sort, Qt::SortOrder order);

    // Neblokuje: ak jadro práve pracuje, vráti nullopt.
    std::optional<Entry> entryAt(quint32 viewId, quint32 index) const;
    quint32 resultCount(quint32 viewId) const;

    const DatabaseOptions &options() const { return m_options; }

Q_SIGNALS:
    void loadFinished(quint32 files, quint32 folders);
    void scanStarted();
    void scanFinished(quint32 files, quint32 folders);
    void changed(quint32 files, quint32 folders); // zmena zo sledovania naživo
    void progress(const QString &message);
    // complete = false, ak bolo hľadanie prerušené (napr. novším dotazom)
    void searchFinished(quint32 viewId, quint32 files, quint32 folders, bool complete);
    void sortFinished(quint32 viewId, quint32 files, quint32 folders);
    // výsledky pohľadu sa zmenili zo sledovania naživo
    void viewChanged(quint32 viewId, quint32 files, quint32 folders);

private:
    DatabaseOptions m_options;
    KisDb *m_db = nullptr;
};

} // namespace KdeIsIt

Q_DECLARE_OPERATORS_FOR_FLAGS(KdeIsIt::SearchFlags)

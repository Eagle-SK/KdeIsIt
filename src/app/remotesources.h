// SPDX-License-Identifier: GPL-2.0-or-later
// Vzdialené a pomalé disky v hľadaní (PLAN §2, Vzdialené disky). Disk sa nikdy neprechádza
// cez sieť ani nesleduje a automount sa neprebúdza — jeho obsah prichádza zo súboru indexu:
//
//  - sshfs (z /etc/fstab a pripojených diskov): index vytvára na serveri kdeisit-server,
//    KdeIsIt si ho pravidelne stiahne cez rsync/SSH s tými istými prihlasovacími údajmi ako
//    sshfs a zobrazí ho pod miestnou cestou disku;
//  - disky bez SSH (SMB, NFS…) z CrawlPaths: prejdú sa lokálne do vlastného súboru indexu
//    v nastavenom intervale, len keď sú práve pripojené.
//
// Nastavenia: ~/.config/kdeisitrc, skupina [Remote]: Enabled, Interval, ServerIndex,
// CrawlPaths, CrawlInterval.
#pragma once

#include "database.h"

#include <QHash>
#include <QObject>
#include <QTimer>

#include <memory>

class QProcess;

class RemoteSources : public QObject
{
    Q_OBJECT
public:
    explicit RemoteSources(QObject *parent = nullptr);
    ~RemoteSources() override;

    // zdroje pre DatabaseOptions::imports (zisťuje sa bez siete a bez prebúdzania diskov)
    QList<KdeIsIt::ImportedSource> imports() const;
    // začne sťahovať / prechádzať; zmenený zdroj sa v indexe obnoví cez db->rescanPath()
    void start(KdeIsIt::Database *db);

private:
    struct Server {
        QString target;          // user@host
        QStringList sshArgs;     // -p, -o IdentityFile=… zo sshfs
        QString cacheFile;
        QStringList mountPoints; // miestne cesty diskov z tohto servera
        QProcess *process = nullptr;
    };
    struct Crawl {
        QString path;
        QString cacheFile;
    };

    void detectServers();
    void fetch(Server &server);
    void fetchAll();
    void crawlDue();
    void crawlNext();

    KdeIsIt::Database *m_db = nullptr;
    QList<KdeIsIt::ImportedSource> m_imports;
    QList<Server> m_servers;
    QList<Crawl> m_crawls;
    QString m_serverIndex;
    int m_crawlInterval = 3600;
    QTimer m_fetchTimer;
    QTimer m_crawlTimer;
    QStringList m_crawlQueue;
    std::unique_ptr<KdeIsIt::Database> m_crawler; // práve prechádzaný pomalý disk
};

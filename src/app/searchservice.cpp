// SPDX-License-Identifier: GPL-2.0-or-later
#include "searchservice.h"

#include <QDBusConnection>
#include <QDBusMetaType>
#include <QTimer>

using namespace KdeIsIt;

SearchService::SearchService(Database *db, QObject *parent)
    : QObject(parent)
    , m_db(db)
{
    qDBusRegisterMetaType<QList<qlonglong>>();
    qDBusRegisterMetaType<QList<bool>>();
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/Search"), this, QDBusConnection::ExportScriptableSlots);

    connect(m_db, &Database::searchFinished, this, [this](quint32 view, quint32 files, quint32 folders, bool complete) {
        if (view == ServiceView && m_busy && complete)
            finish(files + folders);
    });
}

QString SearchService::folderQuery(const QString &folder, const QString &query)
{
    if (folder.isEmpty())
        return query;
    QString f = folder;
    f.replace(QLatin1Char('"'), QString()); // úvodzovky by rozbili dotaz
    return QStringLiteral("infolder:\"%1\" %2").arg(f, query);
}

void SearchService::setReady()
{
    m_ready = true;
    startNext();
}

void SearchService::Find(const QString &query, const QString &folder, uint limit)
{
    // odpoveď príde až po hľadaní v engine
    setDelayedReply(true);
    m_queue.enqueue({message(), query, folder, limit == 0 ? 10000u : limit});
    startNext();
}

void SearchService::startNext()
{
    if (!m_ready || m_busy || m_queue.isEmpty())
        return;
    m_busy = true;
    const Request &r = m_queue.head();
    m_db->search(ServiceView, folderQuery(r.folder, r.query));
}

void SearchService::finish(quint32 count)
{
    const Request r = m_queue.head();
    QStringList paths;
    QList<qlonglong> sizes, mtimes;
    QList<bool> isFolder;
    const quint32 n = qMin<quint32>(count, r.limit);
    for (quint32 i = 0; i < n; ++i) {
        auto e = m_db->entryAt(ServiceView, i);
        if (!e) {
            // engine je na okamih zaneprázdnený (zmena na disku) — skúsiť o chvíľu
            QTimer::singleShot(20, this, [this, count] { finish(count); });
            return;
        }
        paths << e->fullPath();
        sizes << e->size;
        mtimes << e->modified.toSecsSinceEpoch();
        isFolder << e->isFolder;
    }
    m_queue.dequeue();
    QDBusMessage reply = r.message.createReply();
    reply << paths << QVariant::fromValue(sizes) << QVariant::fromValue(mtimes) << QVariant::fromValue(isFolder);
    QDBusConnection::sessionBus().send(reply);
    m_busy = false;
    startNext();
}

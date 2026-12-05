// SPDX-License-Identifier: GPL-2.0-or-later
// D-Bus rozhranie hľadania pre ostatné časti KDE (doplnok kdeisit: v Dolphine,
// neskôr KRunner). Index je v pamäti len raz — v bežiacom KdeIsIt.
//
//   služba    sk.martinsky.kdeisit
//   objekt    /Search
//   rozhranie sk.martinsky.kdeisit.Search
//   Find(query s, folder s, limit u) → (paths as, sizes ax, mtimes ax, folders ab)
#pragma once

#include "database.h"

#include <QDBusContext>
#include <QDBusMessage>
#include <QObject>
#include <QQueue>

class SearchService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "sk.martinsky.kdeisit.Search")
public:
    SearchService(KdeIsIt::Database *db, QObject *parent = nullptr);

    // index je načítaný → môžu sa vybavovať čakajúce požiadavky
    void setReady();

    static QString folderQuery(const QString &folder, const QString &query);

public Q_SLOTS:
    Q_SCRIPTABLE void Find(const QString &query, const QString &folder, uint limit);

private:
    struct Request {
        QDBusMessage message;
        QString query;
        QString folder;
        uint limit;
    };
    void startNext();
    void finish(quint32 count);

    static constexpr quint32 ServiceView = 2; // pohľad okna je 1
    KdeIsIt::Database *m_db;
    QQueue<Request> m_queue;
    bool m_ready = false;
    bool m_busy = false;
};

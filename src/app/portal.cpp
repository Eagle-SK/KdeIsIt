// SPDX-License-Identifier: GPL-2.0-or-later
#include "portal.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QFileInfo>

#include <fcntl.h>
#include <unistd.h>

bool Portal::trashFile(const QString &path)
{
    // Portál prijme len popisovač s O_PATH bez O_NOFOLLOW (O_RDONLY berie ako „bez práva zápisu“)
    // a aplikácia musí mať do súboru právo zapisovať (--filesystem=host, nie host:ro).
    // Bez O_NOFOLLOW by šiel do koša cieľ symbolického odkazu, nie odkaz — odkazy preto nie.
    if (QFileInfo(path).isSymLink())
        return false;
    const int fd = ::open(QFile::encodeName(path).constData(), O_PATH | O_CLOEXEC);
    if (fd < 0)
        return false;
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
                                                       QStringLiteral("/org/freedesktop/portal/desktop"),
                                                       QStringLiteral("org.freedesktop.portal.Trash"),
                                                       QStringLiteral("TrashFile"));
    call << QVariant::fromValue(QDBusUnixFileDescriptor(fd)); // QDBusUnixFileDescriptor si popisovač zduplikuje
    ::close(fd);
    const QDBusReply<uint> reply = QDBusConnection::sessionBus().call(call);
    return reply.isValid() && reply.value() == 1;
}

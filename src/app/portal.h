// SPDX-License-Identifier: GPL-2.0-or-later
// Volania XDG portálov pre beh vo Flatpaku (KSandbox::isFlatpak()). KIO v sandboxe
// otvára súbory cez portál OpenURI sám, kôš však nie: KIO::trash by súbor presunul
// do koša vnútri sandboxu (~/.var/app/…), ktorý Dolphin ani systém nevidia.
#pragma once

#include <QString>

namespace Portal
{
// Presunie súbor alebo priečinok do koša používateľa (org.freedesktop.portal.Trash).
bool trashFile(const QString &path);
}

// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QVariantMap>

// Pictures of the screen, straight from KWin. KWin only allows this for programs whose
// .desktop file lists org.kde.KWin.ScreenShot2 under X-KDE-DBUS-Restricted-Interfaces.
namespace Capture {
struct Shot { QImage image; QString error; };
Shot workspace(bool cursor, bool withYescap = false);
Shot window(const QString &uuid, bool cursor, bool decoration = true, bool shadow = false);
Shot activeWindow(bool cursor);
}

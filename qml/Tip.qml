// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic as C

C.ToolTip {
    id: tip
    delay: 500
    padding: 8
    font.family: Theme.font
    font.pixelSize: 12
    contentItem: Text { text: tip.text; font: tip.font; color: Theme.text; textFormat: Text.PlainText }
    background: Rectangle { color: Theme.crust; radius: 8; border.color: Theme.surface1 }
}

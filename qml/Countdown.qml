// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.layershell as LayerShell

Window {
    LayerShell.Window.scope: "yescap-countdown"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop
    LayerShell.Window.margins.top: 80
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
    width: 84
    height: 84
    color: "transparent"
    title: "yescap countdown"
    visible: true
    Rectangle {
        anchors.fill: parent
        radius: 42
        color: Theme.base
        border.color: Theme.lavender
        border.width: 3
        Glyph { anchors.centerIn: parent; text: Cap.countdown; color: Theme.text; font.pixelSize: 34; font.bold: true }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Cap.cancel() }
    }
}

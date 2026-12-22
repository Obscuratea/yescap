// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.layershell as LayerShell

// A thin red frame just outside the recorded area, so it is never in the video. Clicks go through it.
Window {
    id: frame
    required property rect area
    readonly property var on: Cap.screens.find(s => {
        const g = s.geometry, x = area.x + area.width / 2, y = area.y + area.height / 2;
        return x >= g.x && x < g.x + g.width && y >= g.y && y < g.y + g.height;
    }) || Cap.screens[0]
    readonly property int line: 3

    LayerShell.Window.scope: "yescap-frame"
    LayerShell.Window.screen: on
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorLeft
    LayerShell.Window.margins.left: area.x - on.geometry.x - line
    LayerShell.Window.margins.top: area.y - on.geometry.y - line
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
    flags: Qt.WindowTransparentForInput
    width: area.width + 2 * line
    height: area.height + 2 * line
    color: "transparent"
    title: "yescap recording"
    visible: true

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.color: Theme.red
        border.width: frame.line
    }
}

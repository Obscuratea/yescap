// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// Close-up of the pixels at the pointer, with its position.
Rectangle {
    id: lens
    property point at          // on this screen
    property rect screenArea
    property int serial
    property color ring: Theme.lavender
    readonly property int across: 21

    width: 21 * 8
    height: width + 26
    radius: 12
    color: Theme.base
    border.color: ring
    border.width: 2
    clip: true

    Shot {
        x: 2; y: 2
        width: parent.width - 4; height: width
        serial: lens.serial
        sharp: true
        area: lens.screenArea
        view: Qt.rect(Math.floor(lens.at.x) - 10, Math.floor(lens.at.y) - 10, lens.across, lens.across)
    }
    Rectangle {
        // The pixel under the pointer.
        readonly property real cell: (lens.width - 4) / lens.across
        x: 2 + 10 * cell - 1; y: 2 + 10 * cell - 1
        width: cell + 2; height: cell + 2
        color: "transparent"
        border.color: lens.ring
        border.width: 1
    }
    Glyph {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 5 }
        text: Math.floor(lens.at.x) + ", " + Math.floor(lens.at.y)
        color: Theme.subtext
        font.pixelSize: 12
    }
}

// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A round-ended button with an icon (a code point in the Nerd Font), a label, or both.
Rectangle {
    id: button
    property int icon: 0
    property string text: ""
    property string tip: ""
    property bool on: false
    property color accent: Theme.lavender
    property color ink: on ? Theme.crust : enabled ? Theme.text : Theme.overlay
    property int size: 36
    signal clicked()

    implicitHeight: size
    implicitWidth: text ? row.implicitWidth + 24 : size
    radius: height / 2
    color: on ? (area.containsMouse ? Qt.lighter(accent, 1.08) : accent) : area.pressed ? Theme.surface1 : area.containsMouse && enabled ? Theme.surface0 : "transparent"
    opacity: enabled ? 1 : 0.6
    Behavior on color { ColorAnimation { duration: 90 } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Glyph {
            visible: button.icon > 0
            text: button.icon > 0 ? String.fromCodePoint(button.icon) : ""
            color: button.ink
            font.family: Theme.icons
            font.pixelSize: 18
            anchors.verticalCenter: parent.verticalCenter
        }
        Glyph {
            visible: button.text !== ""
            text: button.text
            color: button.ink
            font.pixelSize: 13
            font.bold: button.on
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: button.clicked()
    }
    Tip { visible: area.containsMouse && button.tip !== ""; text: button.tip }
}

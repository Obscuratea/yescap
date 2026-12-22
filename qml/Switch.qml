// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A labelled on/off setting, stored under `key`.
Item {
    id: row
    property string text
    property string about: ""
    property string key: ""
    property bool on: false
    signal toggled(bool on)
    width: parent.width
    height: about ? 48 : 36
    Component.onCompleted: if (key) on = Cap.setting(key, on)

    Column {
        anchors { left: parent.left; right: track.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
        spacing: 2
        Glyph { text: row.text; color: Theme.text }
        Glyph { visible: row.about !== ""; width: parent.width; elide: Text.ElideRight; text: row.about; color: Theme.subtext; font.pixelSize: 12 }
    }
    Rectangle {
        id: track
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 46; height: 26; radius: 13
        color: row.on ? Theme.green : Theme.surface1
        Behavior on color { ColorAnimation { duration: 90 } }
        Rectangle {
            x: row.on ? parent.width - width - 4 : 4
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18; radius: 9
            color: row.on ? Theme.crust : Theme.text
            Behavior on x { NumberAnimation { duration: 90 } }
        }
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        // Without a key the owner decides, and `on` follows.
        onClicked: {
            const now = !row.on;
            if (row.key) {
                row.on = now;
                Cap.setSetting(row.key, now);
            }
            row.toggled(now);
        }
    }
}

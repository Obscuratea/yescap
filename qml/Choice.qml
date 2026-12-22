// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// A labelled setting with a few options side by side: [{value, text, tip}].
Item {
    id: row
    property string text
    property string about: ""
    property string key
    property var options: []
    property var value
    width: parent.width
    height: about ? 48 : 40
    Component.onCompleted: value = Cap.setting(key, value)

    Column {
        anchors { left: parent.left; right: buttons.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
        spacing: 2
        Glyph { text: row.text; color: Theme.text }
        Glyph { visible: row.about !== ""; width: parent.width; elide: Text.ElideRight; text: row.about; color: Theme.subtext; font.pixelSize: 12 }
    }
    Row {
        id: buttons
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        spacing: 2
        Repeater {
            model: row.options
            Button {
                required property var modelData
                size: 32
                text: modelData.text
                tip: modelData.tip || ""
                on: row.value == modelData.value
                onClicked: { row.value = modelData.value; Cap.setSetting(row.key, modelData.value); }
            }
        }
    }
}

// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The column of drawing tools.
Rectangle {
    id: tools
    required property var canvas
    readonly property var list: [
        {id: "select", icon: 0xf01c0, tip: "Select and move (S)"},
        {id: "crop", icon: 0xf019e, tip: "Crop (C)"},
        {},
        {id: "arrow", icon: 0xf005c, tip: "Arrow (A)"},
        {id: "line", icon: 0xf055e, tip: "Line (L)"},
        {id: "pen", icon: 0xf0f49, tip: "Pen (P)"},
        {id: "highlight", icon: 0xf0652, tip: "Highlighter (H)"},
        {id: "box", icon: 0xf0e5f, tip: "Box (R)"},
        {id: "ellipse", icon: 0xf0766, tip: "Ellipse (E)"},
        {id: "text", icon: 0xf0284, tip: "Text (T)"},
        {id: "number", icon: 0xf0ca0, tip: "Numbered steps (N)"},
        {},
        {id: "pixelate", icon: 0xf013a, tip: "Pixelate (X)"},
        {id: "blur", icon: 0xf00b5, tip: "Blur (B)"},
        {id: "spotlight", icon: 0xf04c9, tip: "Spotlight: darken everything else (O)"}
    ]
    width: 52
    height: column.implicitHeight + 16
    radius: 26
    color: Theme.base
    border.color: Theme.surface0
    Column {
        id: column
        anchors.centerIn: parent
        spacing: 3
        Repeater {
            model: tools.list
            delegate: Item {
                required property var modelData
                width: 36
                height: modelData.id ? 36 : 9
                Rectangle { visible: !parent.modelData.id; anchors.centerIn: parent; width: 24; height: 1; color: Theme.surface1 }
                Button {
                    visible: !!parent.modelData.id
                    icon: parent.modelData.icon || 0
                    tip: parent.modelData.tip || ""
                    on: !tools.canvas.textMode && tools.canvas.tool === parent.modelData.id
                    accent: Theme.peach
                    onClicked: tools.canvas.tool = parent.modelData.id
                }
            }
        }
    }
}

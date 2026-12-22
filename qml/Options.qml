// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs

// Settings of the current tool, or of the selected mark.
Row {
    id: options
    required property var canvas
    readonly property string of: canvas.styleOf
    readonly property bool redaction: of === "pixelate" || of === "blur"
    readonly property bool drawn: ["pen", "highlight", "line", "arrow", "box", "ellipse", "text", "number"].includes(of)
    spacing: 8

    component Label: Glyph { color: Theme.subtext; font.pixelSize: 12; height: 36 }

    Row {
        visible: options.drawn
        spacing: 5
        anchors.verticalCenter: parent.verticalCenter
        Repeater {
            model: ["#f33b5b", "#ff8a3d", "#f9e24f", "#40c463", "#2fa8ff", "#a56bff", "#ffffff", "#11111b"]
            Rectangle {
                required property string modelData
                readonly property bool on: Qt.colorEqual(options.canvas.color, modelData)
                width: 24; height: 24; radius: 12
                color: modelData
                border.color: on ? Theme.lavender : Theme.surface1
                border.width: on ? 3 : 1
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: options.canvas.color = parent.modelData }
            }
        }
        Button {
            size: 24; icon: 0xf03d8; tip: "Another color"
            onClicked: { dialog.selectedColor = options.canvas.color; dialog.open(); }
            ColorDialog { id: dialog; onAccepted: options.canvas.color = selectedColor }
        }
    }
    Row {
        visible: (options.drawn && options.of !== "text") || (options.redaction && options.canvas.brush)
        spacing: 8
        Label { text: options.of === "number" || options.redaction ? "Size" : "Width" }
        Slider {
            anchors.verticalCenter: parent.verticalCenter
            from: options.of === "number" ? 20 : options.redaction || options.of === "highlight" ? 8 : 1
            to: options.of === "number" ? 120 : options.redaction ? 160 : options.of === "highlight" ? 80 : 40
            value: options.canvas.lineWidth
            onMoved: v => options.canvas.lineWidth = v
        }
        Label { text: Math.round(options.canvas.lineWidth); width: 24 }
    }
    Row {
        visible: options.of === "text"
        spacing: 8
        Label { text: "Size" }
        Slider { anchors.verticalCenter: parent.verticalCenter; from: 10; to: 144; value: options.canvas.fontSize; onMoved: v => options.canvas.fontSize = v }
        Label { text: Math.round(options.canvas.fontSize); width: 24 }
    }
    Row {
        visible: options.redaction
        spacing: 8
        Label { text: options.of === "pixelate" ? "Pixels" : "Strength" }
        Slider { anchors.verticalCenter: parent.verticalCenter; from: 4; to: 64; value: options.canvas.strength; onMoved: v => options.canvas.strength = v }
        Label { text: Math.round(options.canvas.strength); width: 24 }
        Button { visible: !options.canvas.hasSelection; icon: 0xf0e5f; text: "Box"; on: !options.canvas.brush; tip: "Drag a box over it"; onClicked: options.canvas.brush = false }
        Button { visible: !options.canvas.hasSelection; icon: 0xf00e3; text: "Brush"; on: options.canvas.brush; tip: "Paint over it"; onClicked: options.canvas.brush = true }
    }
    Row {
        visible: ["box", "ellipse", "text"].includes(options.of)
        spacing: 2
        Button { text: options.of === "text" ? "Plain" : "Outline"; on: options.canvas.fill === 0; onClicked: options.canvas.fill = 0 }
        Button { text: "Tinted"; on: options.canvas.fill === 1; onClicked: options.canvas.fill = 1 }
        Button { text: "Solid"; on: options.canvas.fill === 2; tip: options.of === "text" ? "On a colored label" : "Hides what is under it completely"; onClicked: options.canvas.fill = 2 }
    }
    Button { visible: options.drawn && options.of !== "highlight"; icon: 0xf0637; on: options.canvas.shadow; tip: "Soft shadow"; onClicked: options.canvas.shadow = !options.canvas.shadow }
    Button { visible: options.canvas.hasSelection; icon: 0xf0a7a; ink: Theme.red; tip: "Delete (Del)"; onClicked: options.canvas.removeSelected() }

    Label { visible: options.of === "select" && !options.canvas.hasSelection; text: "Click a mark to change it, drag to move it, double-click text to edit it." }
    Label { visible: options.of === "spotlight" && !options.canvas.hasSelection; text: "Drag over what should stand out." }
    Row {
        visible: options.canvas.cropping
        spacing: 8
        Label { text: options.canvas.cropBox.width + " × " + options.canvas.cropBox.height }
        Button { icon: 0xf012c; text: "Crop"; on: true; accent: Theme.green; tip: "Enter, or double-click"; onClicked: options.canvas.applyCrop() }
        Button { text: "Cancel"; tip: "Esc"; onClicked: options.canvas.tool = "select" }
    }
}

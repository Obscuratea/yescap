// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

Item {
    id: slider
    property real from: 0
    property real to: 100
    property real value: 0
    property color accent: Theme.lavender
    signal moved(real value)
    implicitWidth: 120
    implicitHeight: 28

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width; height: 6; radius: 3
        color: Theme.surface1
        Rectangle { width: knob.x + knob.width / 2; height: parent.height; radius: 3; color: slider.accent }
    }
    Rectangle {
        id: knob
        x: Math.max(0, Math.min(1, (slider.value - slider.from) / (slider.to - slider.from))) * (slider.width - width)
        anchors.verticalCenter: parent.verticalCenter
        width: 16; height: 16; radius: 8
        color: Theme.text
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        function put(x) { slider.moved(Math.round(slider.from + Math.max(0, Math.min(1, (x - 8) / (width - 16))) * (slider.to - slider.from))); }
        onPressed: mouse => put(mouse.x)
        onPositionChanged: mouse => put(mouse.x)
        onWheel: wheel => slider.moved(Math.max(slider.from, Math.min(slider.to, slider.value + Math.sign(wheel.angleDelta.y) * Math.max(1, Math.round((slider.to - slider.from) / 40)))))
    }
}

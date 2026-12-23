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

    // The fill is the value. The dot sits inside its end, with the same space on three sides.
    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width; height: 18; radius: height / 2
        color: Theme.surface0
        Rectangle {
            width: height + Math.max(0, Math.min(1, (slider.value - slider.from) / (slider.to - slider.from))) * (track.width - height)
            height: parent.height
            radius: height / 2
            color: slider.accent
            Rectangle {
                anchors { right: parent.right; rightMargin: 3; verticalCenter: parent.verticalCenter }
                width: 12; height: 12; radius: 6
                color: Theme.crust
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        function put(x) { slider.moved(Math.round(slider.from + Math.max(0, Math.min(1, (x - track.height / 2) / (width - track.height))) * (slider.to - slider.from))); }
        onPressed: mouse => put(mouse.x)
        onPositionChanged: mouse => put(mouse.x)
        onWheel: wheel => slider.moved(Math.max(slider.from, Math.min(slider.to, slider.value + Math.sign(wheel.angleDelta.y) * Math.max(1, Math.round((slider.to - slider.from) / 40)))))
    }
}

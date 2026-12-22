// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// The controls at the bottom of the overlay.
Rectangle {
    id: bar
    property bool quick: Cap.setting("Quick", false)   // take the area as soon as the mouse is let go
    property bool sound: Cap.setting("Sound", true)
    property bool mic: Cap.setting("Mic", false)
    property bool cursor: Cap.setting("VideoCursor", true)
    property int fps: Cap.setting("Fps", 60)
    property int quality: Cap.setting("Quality", 1)
    function put(name, key, value) { bar[name] = value; Cap.setSetting(key, value); }

    width: row.implicitWidth + 20
    height: 56
    radius: height / 2
    color: Theme.base
    border.color: Theme.surface1
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: {} } // nothing falls through

    component Line: Rectangle { width: 1; height: 24; color: Theme.surface1; anchors.verticalCenter: parent.verticalCenter }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Button { icon: 0xf0100; text: "Photo"; on: !Cap.video; accent: Theme.green; tip: "Screenshot (V switches)"; onClicked: Cap.video = false }
        Button { icon: 0xf0567; text: "Video"; on: Cap.video; accent: Theme.red; tip: "Recording (V switches)"; onClicked: Cap.video = true }
        Line {}
        Button { icon: 0xf0489; text: "Area"; on: Cap.mode === "area"; tip: "Drag out an area (1)"; onClicked: Cap.mode = "area" }
        Button { icon: 0xf0614; text: "Window"; on: Cap.mode === "window"; tip: "Click a window (2)"; onClicked: Cap.mode = "window" }
        Button { icon: 0xf0379; text: "Screen"; on: Cap.mode === "screen"; tip: "Click a screen (3)"; onClicked: Cap.mode = "screen" }
        Button { visible: !Cap.video && Cap.screens.length > 1; icon: 0xf037a; tip: "All screens at once"; onClicked: Cap.takeEverything("edit") }
        Line {}
        Button { visible: !Cap.video; icon: 0xf140b; on: bar.quick; tip: "Quick: take the area as soon as you let go"; onClicked: bar.put("quick", "Quick", !bar.quick) }
        Button { visible: Cap.video; icon: bar.sound ? 0xf057e : 0xf0581; on: bar.sound; accent: Theme.sapphire; tip: bar.sound ? "PC sound is recorded" : "PC sound is not recorded"; onClicked: bar.put("sound", "Sound", !bar.sound) }
        Button { visible: Cap.video; icon: bar.mic ? 0xf036c : 0xf036d; on: bar.mic; accent: Theme.sapphire; tip: bar.mic ? "Your mic is recorded" : "Your mic is not recorded"; onClicked: bar.put("mic", "Mic", !bar.mic) }
        Button { visible: Cap.video; icon: bar.cursor ? 0xf037d : 0xf037e; on: bar.cursor; accent: Theme.sapphire; tip: bar.cursor ? "The pointer is in the video" : "The pointer is left out"; onClicked: bar.put("cursor", "VideoCursor", !bar.cursor) }
        Button { visible: Cap.video; text: bar.fps + " fps"; tip: "Frames per second"; onClicked: bar.put("fps", "Fps", bar.fps === 30 ? 60 : bar.fps === 60 ? 120 : 30) }
        Button { visible: Cap.video; text: ["Small file", "High quality", "Best quality"][bar.quality]; tip: "Quality. The codec is in the settings."; onClicked: bar.put("quality", "Quality", (bar.quality + 1) % 3) }
        Button { icon: 0xf051b; text: "3 s"; tip: "Unfreeze, and come back in 3 seconds"; onClicked: Cap.beginLater(3) }
        Button { icon: 0xf051b; text: "10 s"; tip: "Unfreeze, and come back in 10 seconds"; onClicked: Cap.beginLater(10) }
        Line {}
        Button { icon: 0xf0770; tip: "Open the editor without a screenshot"; objectName: "folder"; onClicked: Cap.leaveTo("editor") }
        Button { icon: 0xf0493; tip: "Settings"; objectName: "gear"; onClicked: Cap.leaveTo("settings") }
        Button { icon: 0xf0156; tip: "Cancel (Esc)"; onClicked: Cap.cancel() }
    }
}

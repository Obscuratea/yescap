// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs

Window {
    id: settings
    title: "Settings"
    color: Theme.crust
    width: 760
    height: 820
    minimumWidth: 680
    minimumHeight: 480

    component Card: Rectangle {
        default property alias content: column.data
        property alias title: heading.text
        property int icon
        width: parent.width
        height: column.implicitHeight + 36
        radius: 22
        color: Theme.base
        border.color: Theme.surface0
        Column {
            id: column
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 18 }
            spacing: 6
            Row {
                spacing: 10
                height: 28
                Glyph { text: String.fromCodePoint(icon); font.family: Theme.icons; font.pixelSize: 18; color: Theme.peach }
                Glyph { id: heading; color: Theme.peach; font.bold: true; font.pixelSize: 15 }
            }
        }
    }
    component Folder: Item {
        id: place
        property bool video
        property string path: Cap.folder(video)
        width: parent.width
        height: 48
        Column {
            anchors { left: parent.left; right: change.left; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 2
            Glyph { text: "Save to"; color: Theme.text }
            Glyph { width: parent.width; elide: Text.ElideMiddle; text: place.path; color: Theme.subtext; font.pixelSize: 12 }
        }
        Button { id: change; anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            size: 32; icon: 0xf0770; text: "Change"; onClicked: dialog.open() }
        FolderDialog {
            id: dialog
            title: "Folder for " + (place.video ? "recordings" : "screenshots")
            currentFolder: "file://" + place.path
            onAccepted: { Cap.setFolder(place.video, selectedFolder); place.path = Cap.folder(place.video); }
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: cards.implicitHeight + 32
        boundsBehavior: Flickable.StopAtBounds
        focus: true
        Keys.onEscapePressed: settings.close()
        Column {
            id: cards
            x: 16; y: 16
            width: flick.width - 32
            spacing: 12

            Card {
                title: "Screenshots"; icon: 0xf0100
                Folder {}
                Switch { key: "Quick"; text: "Take the area at once"; about: "Opens as soon as you let go of the mouse. Off: adjust it first, then press Enter." }
                Switch { key: "AutoCopy"; text: "Copy every screenshot"; about: "Ready to paste while the editor opens." }
                Switch { key: "PhotoCursor"; text: "Show the mouse pointer" }
            }
            Card {
                title: "Recording"; icon: 0xf0567
                Folder { video: true }
                Choice {
                    key: "Codec"; value: "auto"
                    text: "Video codec"
                    about: Cap.codecs.length === 0 ? "No encoder found. Install GStreamer's plugins for your graphics card, or x264."
                         : !Cap.codecs[0].hardware ? "Your graphics card offers none, so the processor does the work."
                         : "AV1 makes the smallest files, H.264 plays everywhere."
                    options: [{value: "auto", text: "Auto" + (Cap.codecs.length ? " (" + Cap.codecs[0].name + ")" : ""), tip: "The best one your PC can do"}]
                             .concat(Cap.codecs.map(c => ({value: c.id, text: c.name, tip: c.hardware ? "On the graphics card" : "On the processor"})))
                }
                Choice { key: "Quality"; value: 1; text: "Quality"; options: [{value: 0, text: "Small file"}, {value: 1, text: "High"}, {value: 2, text: "Best"}] }
                Choice { key: "Fps"; value: 60; text: "Frames per second"; options: [{value: 30, text: "30"}, {value: 60, text: "60"}, {value: 120, text: "120"}] }
                Switch { key: "Sound"; on: true; text: "Record the sound of the PC" }
                Switch { key: "Mic"; text: "Record the microphone" }
                Switch { key: "VideoCursor"; on: true; text: "Show the mouse pointer" }
            }
            Card {
                title: "Text in pictures"; icon: 0xf05ca
                Glyph {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.subtext
                    font.pixelSize: 12
                    bottomPadding: 4
                    text: "Pick the languages you come across. They are read together, so mixed pictures work, but each one takes extra time. Languages with an arrow are downloaded from the Tesseract project first."
                }
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: Cap.languages
                        Button {
                            required property var modelData
                            readonly property bool coming: Cap.downloading === modelData.code
                            size: 32
                            on: modelData.on
                            accent: Theme.sapphire
                            enabled: modelData.installed || Cap.downloading === ""
                            icon: modelData.installed ? 0 : 0xf01da
                            text: modelData.name + (coming ? "…" : "")
                            color: on ? accent : Theme.surface0
                            onClicked: Cap.useLanguage(modelData.code, !modelData.on)
                        }
                    }
                }
            }
            Card {
                title: "Shortcuts"; icon: 0xf030c
                Rectangle {
                    visible: Cap.keysTaken
                    width: parent.width
                    height: 60
                    radius: 14
                    color: Theme.surface0
                    Glyph {
                        anchors { left: parent.left; right: take.left; margins: 14; verticalCenter: parent.verticalCenter }
                        wrapMode: Text.WordWrap
                        text: "Some of these keys belong to another program, probably Spectacle."
                        color: Theme.text
                        font.pixelSize: 13
                    }
                    Button { id: take; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                            text: "Use them for yescap"; on: true; accent: Theme.green; onClicked: Cap.takeKeys() }
                }
                Repeater {
                    model: Cap.shortcuts
                    Item {
                        required property var modelData
                        width: parent.width
                        height: 26
                        Glyph { anchors.verticalCenter: parent.verticalCenter; text: modelData.text; color: Theme.text; font.pixelSize: 13 }
                        Glyph { anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            text: modelData.keys || "none"; color: Theme.lavender; font.pixelSize: 13 }
                    }
                }
                Button { size: 32; icon: 0xf0493; text: "Change in System Settings"; onClicked: Cap.openKeySettings() }
            }
            Card {
                title: "General"; icon: 0xf0493
                Switch {
                    text: "Start at login"
                    about: "The shortcuts only work while yescap runs."
                    on: Cap.autostart
                    onToggled: v => Cap.autostart = v
                }
                Glyph { text: "yescap " + Cap.version; color: Theme.overlay; font.pixelSize: 12 }
            }
        }
    }
    // Where you are in the list.
    Rectangle {
        visible: flick.visibleArea.heightRatio < 1
        x: parent.width - 8
        y: flick.visibleArea.yPosition * flick.height
        width: 4; radius: 2
        height: flick.visibleArea.heightRatio * flick.height
        color: Theme.surface1
    }
}

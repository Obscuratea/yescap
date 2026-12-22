// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs
import yescap

Window {
    id: editor
    property int key: 0
    property bool empty: true
    property string note: ""
    signal gone()                   // really closed
    property bool leaving: false    // asked to close with unsaved markup

    title: empty ? "yescap" : "Screenshot " + canvas.pictureSize.width + " × " + canvas.pictureSize.height + (canvas.modified ? " *" : "")
    color: Theme.crust
    minimumWidth: 900
    minimumHeight: 660
    width: 1100
    height: 760

    Component.onCompleted: {
        empty = !Cap.load(canvas, key);
        if (!empty) {
            const s = Cap.screens.find(c => c.name === screen.name)?.geometry ?? Qt.rect(0, 0, 1920, 1080);
            width = Math.max(1100, Math.min(s.width * 0.85, canvas.pictureSize.width + 120));
            height = Math.max(700, Math.min(s.height * 0.85, canvas.pictureSize.height + 170));
        }
        visible = true;
        requestActivate();
        canvas.forceActiveFocus();
        canvas.fit();
    }
    onClosing: close => {
        if (!empty && canvas.modified && !leaving) {
            close.accepted = false;
            leaving = true;
            return;
        }
        gone();
    }

    function say(text) { note = text; noteTimer.restart(); }
    function copy() {
        if (canvas.textMode && canvas.selectedText !== "") {
            Cap.copyText(canvas.selectedText);
            say("Text copied");
        } else if (!empty) {
            Cap.copy(canvas);
            say("Picture copied");
        }
    }
    function save(url) {
        if (empty)
            return false;
        const file = Cap.save(canvas, url || "");
        if (file)
            say("Saved to " + file);
        return !!file;
    }
    Timer { id: noteTimer; interval: 5000; onTriggered: editor.note = "" }

    FileDialog {
        id: openDialog
        title: "Open a picture"
        currentFolder: Cap.picturesFolder
        nameFilters: ["Pictures (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.avif *.jxl *.tif *.tiff *.svg)", "All files (*)"]
        onAccepted: editor.openFile(selectedFile)
    }
    FileDialog {
        id: saveDialog
        title: "Save picture as"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: ["PNG (*.png)", "JPEG (*.jpg)", "WebP (*.webp)"]
        onAccepted: editor.save(selectedFile)
    }
    function openFile(url) {
        Cap.open(url);
        if (empty)
            close();
    }
    function paste() {
        if (!Cap.openFromClipboard())
            say("There is no picture on the clipboard");
        else if (empty)
            close();
    }

    Item {
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => {
            const ctrl = event.modifiers & Qt.ControlModifier, shift = event.modifiers & Qt.ShiftModifier, step = shift ? 10 : 1;
            event.accepted = true;
            if (ctrl) {
                switch (event.key) {
                case Qt.Key_Z: shift ? canvas.redo() : canvas.undo(); break;
                case Qt.Key_Y: canvas.redo(); break;
                case Qt.Key_C: editor.copy(); break;
                case Qt.Key_V: editor.paste(); break;
                case Qt.Key_O: openDialog.open(); break;
                case Qt.Key_S: if (shift) { saveDialog.selectedFile = Cap.suggestedFile(); saveDialog.open(); } else editor.save(); break;
                case Qt.Key_N: Cap.begin("area", false); break;
                case Qt.Key_A: if (canvas.textMode) canvas.selectAllText(); break;
                case Qt.Key_T: canvas.textMode = !canvas.textMode; break;
                case Qt.Key_W: editor.close(); break;
                case Qt.Key_0: canvas.fit(); break;
                case Qt.Key_1: canvas.zoomTo(1); break;
                case Qt.Key_Plus: case Qt.Key_Equal: canvas.zoomTo(canvas.zoom * 1.25); break;
                case Qt.Key_Minus: canvas.zoomTo(canvas.zoom / 1.25); break;
                default: event.accepted = false;
                }
                return;
            }
            const tool = {[Qt.Key_S]: "select", [Qt.Key_C]: "crop", [Qt.Key_A]: "arrow", [Qt.Key_L]: "line", [Qt.Key_P]: "pen", [Qt.Key_H]: "highlight",
                          [Qt.Key_R]: "box", [Qt.Key_E]: "ellipse", [Qt.Key_T]: "text", [Qt.Key_N]: "number", [Qt.Key_X]: "pixelate", [Qt.Key_B]: "blur", [Qt.Key_O]: "spotlight"}[event.key];
            if (tool && !editor.empty) {
                canvas.tool = tool;
                return;
            }
            switch (event.key) {
            case Qt.Key_Delete: case Qt.Key_Backspace: canvas.removeSelected(); break;
            case Qt.Key_Left: canvas.nudge(-step, 0); break;
            case Qt.Key_Right: canvas.nudge(step, 0); break;
            case Qt.Key_Up: canvas.nudge(0, -step); break;
            case Qt.Key_Down: canvas.nudge(0, step); break;
            case Qt.Key_Return: case Qt.Key_Enter: if (canvas.cropping) canvas.applyCrop(); break;
            case Qt.Key_Escape:
                if (editor.leaving) editor.leaving = false;
                else if (canvas.cropping) canvas.tool = "select";
                else if (canvas.hasSelection || canvas.selectedText !== "") canvas.deselect();
                else if (canvas.textMode) canvas.textMode = false;
                else editor.close();
                break;
            default: event.accepted = false;
            }
        }

        // ---- Top: files, history, text, zoom, results
        Rectangle {
            id: top
            anchors { top: parent.top; left: parent.left; right: parent.right; margins: 10 }
            height: 48
            radius: 24
            color: Theme.base
            border.color: Theme.surface0
            Row {
                anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }
                spacing: 4
                Button { icon: 0xf0100; text: "New"; tip: "New screenshot (Ctrl+N)"; onClicked: Cap.begin("area", false) }
                Button { icon: 0xf0770; text: "Open"; tip: "Open a picture (Ctrl+O), or drop one here"; onClicked: openDialog.open() }
                Button { icon: 0xf0192; tip: "Paste a picture (Ctrl+V)"; onClicked: editor.paste() }
                Rectangle { width: 1; height: 24; color: Theme.surface1; anchors.verticalCenter: parent.verticalCenter }
                Button { icon: 0xf054c; enabled: canvas.canUndo; tip: "Undo (Ctrl+Z)"; onClicked: canvas.undo() }
                Button { icon: 0xf044e; enabled: canvas.canRedo; tip: "Redo (Ctrl+Shift+Z)"; onClicked: canvas.redo() }
            }
            Row {
                visible: !editor.empty
                anchors.centerIn: parent
                spacing: 4
                Button {
                    objectName: "textToggle"
                    icon: 0xf113d
                    text: canvas.reading ? "Reading…" : "Text"
                    on: canvas.textMode
                    accent: Theme.sapphire
                    tip: "Select and copy the text in the picture (Ctrl+T)"
                    onClicked: canvas.textMode = !canvas.textMode
                }
                Button { text: Math.round(canvas.zoom * 100) + "%"; tip: "Click: actual size or fit. Ctrl+wheel zooms, middle button pans."; onClicked: Math.abs(canvas.zoom - 1) < 0.01 ? canvas.fit() : canvas.zoomTo(1) }
            }
            Row {
                visible: !editor.empty
                anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                spacing: 4
                Button { icon: 0xf0493; tip: "Settings"; onClicked: Cap.settingsWanted() }
                Button { icon: 0xf0cfb; tip: "Save as… (Ctrl+Shift+S)"; onClicked: { saveDialog.selectedFile = Cap.suggestedFile(); saveDialog.open(); } }
                Button { icon: 0xf018f; text: "Copy"; tip: "Ctrl+C"; on: true; accent: Theme.lavender; onClicked: { Cap.copy(canvas); editor.say("Picture copied"); } }
                Button { icon: 0xf0193; text: "Save"; tip: "To Pictures/Screenshots (Ctrl+S)"; on: true; accent: Theme.green; onClicked: editor.save() }
            }
        }

        Tools {
            id: tools
            visible: !editor.empty
            canvas: canvas
            anchors { left: parent.left; leftMargin: 10; verticalCenter: view.verticalCenter }
            scale: Math.min(1, view.height / height)
            transformOrigin: Item.Left
        }

        Item {
            id: view
            anchors { top: top.bottom; bottom: bottom.top; left: parent.left; right: parent.right; topMargin: 10; bottomMargin: 10; leftMargin: 72; rightMargin: 10 }
            clip: true
            Canvas {
                id: canvas
                objectName: "canvas"
                anchors.fill: parent
                visible: !editor.empty
                onTextWanted: (at, pixels, color, text) => field.begin(at, pixels, color, text)
                onReadFailed: why => editor.say(why)
            }
            TextEdit {
                id: field
                objectName: "field"
                visible: false
                padding: 0
                font.family: "Noto Sans"
                font.weight: Font.DemiBold
                selectionColor: Theme.lavender
                selectedTextColor: Theme.crust
                function begin(at, pixels, ink, old) {
                    x = at.x; y = at.y;
                    font.pixelSize = Math.max(4, Math.round(pixels));
                    color = ink;
                    text = old;
                    visible = true;
                    forceActiveFocus();
                    cursorPosition = length;
                }
                function finish() {
                    if (!visible)
                        return;
                    visible = false;
                    canvas.commitText(text);
                }
                onActiveFocusChanged: if (!activeFocus) finish()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape || ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier))) {
                        event.accepted = true;
                        finish();
                        canvas.forceActiveFocus();
                    }
                }
                Rectangle { z: -1; anchors.fill: parent; anchors.margins: -6; color: "#66000000"; radius: 6; border.color: Theme.lavender }
            }
        }

        // ---- Bottom: options of the tool, or the text that was read
        Rectangle {
            id: bottom
            visible: !editor.empty
            anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 10 }
            width: Math.min(parent.width - 20, (canvas.textMode ? words.implicitWidth : options.implicitWidth) + 28)
            height: 48
            radius: 24
            color: Theme.base
            border.color: Theme.surface0
            Options { id: options; canvas: canvas; visible: !canvas.textMode; anchors.centerIn: parent }
            Row {
                id: words
                visible: canvas.textMode
                anchors.centerIn: parent
                spacing: 8
                Glyph {
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.subtext
                    font.pixelSize: 13
                    text: canvas.reading ? "Reading the text…" : canvas.wordCount === 0 ? "No text found. Languages are in the settings."
                          : canvas.selectedText !== "" ? canvas.selectedText.split(/\s+/).length + " words selected" : "Drag over the text to select it. Double-click takes a line."
                }
                Button { visible: canvas.selectedText !== ""; icon: 0xf018f; text: "Copy text"; on: true; accent: Theme.sapphire; tip: "Ctrl+C"; onClicked: editor.copy() }
                Button { visible: canvas.wordCount > 0; icon: 0xf0486; text: "Copy all text"; onClicked: { Cap.copyText(canvas.allText); editor.say("All text copied"); } }
            }
        }
        Rectangle {
            visible: opacity > 0
            opacity: editor.note !== "" ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.quick } }
            anchors { bottom: bottom.top; bottomMargin: 14; horizontalCenter: parent.horizontalCenter }
            width: Math.min(parent.width - 40, noteText.implicitWidth + 32); height: 34; radius: 17
            color: Theme.surface0
            Glyph { id: noteText; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 24); elide: Text.ElideMiddle; text: editor.note; color: Theme.text; font.pixelSize: 13 }
        }

        // ---- Without a picture
        Column {
            visible: editor.empty
            anchors.centerIn: parent
            spacing: 18
            Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: String.fromCodePoint(0xf0100); font.family: Theme.icons; color: Theme.lavender; font.pixelSize: 64 }
            Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: "Take a screenshot, or drop a picture here"; color: Theme.subtext; font.pixelSize: 15 }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8
                Button { icon: 0xf0100; text: "Screenshot"; on: true; accent: Theme.green; onClicked: { Cap.begin("area", false); editor.close(); } }
                Button { icon: 0xf0567; text: "Record"; on: true; accent: Theme.red; onClicked: { Cap.begin("area", true); editor.close(); } }
                Button { icon: 0xf0770; text: "Open picture"; on: true; onClicked: openDialog.open() }
                Button { icon: 0xf0493; text: "Settings"; onClicked: Cap.settingsWanted() }
            }
        }
        DropArea {
            anchors.fill: parent
            onDropped: drop => { if (drop.hasUrls) { drop.accept(); editor.openFile(drop.urls[0]); } }
            Rectangle { anchors.fill: parent; visible: parent.containsDrag; color: "transparent"; border.color: Theme.lavender; border.width: 4 }
        }

        // ---- Unsaved markup
        Rectangle {
            anchors.fill: parent
            visible: editor.leaving
            color: "#99000000"
            MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: editor.leaving = false }
            Rectangle {
                anchors.centerIn: parent
                width: 420; height: 130; radius: 22
                color: Theme.base
                border.color: Theme.surface1
                MouseArea { anchors.fill: parent }
                Glyph { anchors { top: parent.top; topMargin: 26; horizontalCenter: parent.horizontalCenter }
                    text: "Close without saving your markup?"; color: Theme.text }
                Row {
                    anchors { bottom: parent.bottom; bottomMargin: 20; horizontalCenter: parent.horizontalCenter }
                    spacing: 8
                    Button { text: "Save"; on: true; accent: Theme.green; onClicked: if (editor.save()) editor.close(); else editor.leaving = false }
                    Button { text: "Discard"; on: true; accent: Theme.red; onClicked: editor.close() }
                    Button { text: "Keep editing"; onClicked: editor.leaving = false }
                }
            }
        }
    }
}

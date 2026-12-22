// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQml

QtObject {
    id: root

    // One selection, shared by the overlays on all screens. Desktop coordinates.
    property QtObject pick: QtObject {
        property rect area: Qt.rect(0, 0, 0, 0)
        readonly property bool some: area.width > 0 && area.height > 0
        property bool dragging: false
        property point mouse: Qt.point(-1, -1)
        property string screen: ""     // the one with the mouse on it
        readonly property var window: {
            if (Cap.mode !== "window")
                return null;
            return Cap.windows.find(w => mouse.x >= w.rect.x && mouse.x < w.rect.x + w.rect.width && mouse.y >= w.rect.y && mouse.y < w.rect.y + w.rect.height) || null;
        }
    }
    property Connections app: Connections {
        target: Cap
        function onOverlayChanged() {
            if (Cap.overlayOpen) {
                root.pick.area = Qt.rect(0, 0, 0, 0);
                root.pick.dragging = false;
                root.pick.mouse = Qt.point(-1, -1);
            }
        }
        function onSettingsWanted() {
            if (!root.settings)
                root.settings = root.settingsWindow.createObject(null);
            root.settings.show();
            root.settings.raise();
            root.settings.requestActivate();
        }
        function onEditorWanted(key) {
            const w = root.editor.createObject(null, {key: key});
            root.editors = root.editors.concat([w]);
            w.gone.connect(() => { root.editors = root.editors.filter(e => e !== w); w.destroy(); });
        }
    }
    property var editors: []
    property var settings: null
    property Component settingsWindow: Component { Settings { onVisibleChanged: if (!visible) { root.settings = null; destroy(); } } }
    property Component editor: Component { Editor {} }

    property Instantiator overlays: Instantiator {
        model: Cap.overlayOpen ? Cap.screens : []
        delegate: Overlay { pick: root.pick }
    }
    property Instantiator frame: Instantiator {
        model: Cap.recording && Cap.recordRect.width > 0 ? 1 : 0
        delegate: RecordFrame { area: Cap.recordRect }
    }
    property Instantiator countdown: Instantiator {
        model: Cap.countdown > 0 ? 1 : 0
        delegate: Countdown {}
    }
}

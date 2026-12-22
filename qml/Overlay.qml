// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.layershell as LayerShell

// The frozen screen, where you choose what to capture. One per screen.
Window {
    id: overlay
    required property var modelData
    required property QtObject pick
    readonly property rect place: modelData.geometry
    readonly property rect desktop: {
        let l = 1e9, t = 1e9, r = -1e9, b = -1e9;
        for (const s of Cap.screens) {
            const g = s.geometry;
            l = Math.min(l, g.x); t = Math.min(t, g.y); r = Math.max(r, g.x + g.width); b = Math.max(b, g.y + g.height);
        }
        return Qt.rect(l, t, r - l, b - t);
    }
    readonly property bool here: pick.screen === modelData.name
    readonly property bool areaMode: Cap.mode === "area"
    // What stays bright on this screen, in its own coordinates.
    readonly property rect lit: {
        if (areaMode)
            return pick.some ? local(pick.area) : Qt.rect(0, 0, 0, 0);
        if (Cap.mode === "window")
            return pick.window ? local(pick.window.rect) : Qt.rect(0, 0, 0, 0);
        return here ? Qt.rect(0, 0, width, height) : Qt.rect(0, 0, 0, 0);
    }
    function local(r) { return Qt.rect(r.x - place.x, r.y - place.y, r.width, r.height); }

    LayerShell.Window.scope: "yescap-overlay"
    LayerShell.Window.screen: modelData
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive
    width: place.width
    height: place.height
    color: "black"
    title: "yescap"
    visible: true

    function accept(what) {
        if (areaMode) {
            if (!pick.some)
                return;
            Cap.video ? Cap.recordArea(pick.area) : Cap.takeArea(pick.area, what);
        } else if (Cap.mode === "window") {
            if (pick.window)
                Cap.video ? Cap.recordWindow(pick.window.id) : Cap.takeWindow(pick.window.id, what);
        } else {
            const name = pick.screen || modelData.name;
            const g = Cap.screens.find(s => s.name === name).geometry;
            Cap.video ? Cap.recordScreen(name) : Cap.takeArea(Qt.rect(g.x, g.y, g.width, g.height), what);
        }
    }
    function shift(dx, dy, resize) {
        const a = pick.area, d = desktop;
        if (!pick.some)
            return;
        if (resize)
            pick.area = Qt.rect(a.x, a.y, Math.max(1, Math.min(d.x + d.width - a.x, a.width + dx)), Math.max(1, Math.min(d.y + d.height - a.y, a.height + dy)));
        else
            pick.area = Qt.rect(Math.max(d.x, Math.min(d.x + d.width - a.width, a.x + dx)), Math.max(d.y, Math.min(d.y + d.height - a.height, a.y + dy)), a.width, a.height);
    }

    Shot {
        anchors.fill: parent
        serial: Cap.serial
        area: Qt.rect(overlay.place.x - overlay.desktop.x, overlay.place.y - overlay.desktop.y, overlay.place.width, overlay.place.height)
    }

    // Four dark sheets around the bright part.
    component Dim: Rectangle { color: Theme.crust; opacity: 0.55 }
    readonly property real x0: Math.max(0, Math.min(width, lit.x))
    readonly property real y0: Math.max(0, Math.min(height, lit.y))
    readonly property real x1: Math.max(x0, Math.min(width, lit.x + lit.width))
    readonly property real y1: Math.max(y0, Math.min(height, lit.y + lit.height))
    Dim { width: parent.width; height: overlay.y0 }
    Dim { y: overlay.y1; width: parent.width; height: parent.height - overlay.y1 }
    Dim { y: overlay.y0; width: overlay.x0; height: overlay.y1 - overlay.y0 }
    Dim { x: overlay.x1; y: overlay.y0; width: parent.width - overlay.x1; height: overlay.y1 - overlay.y0 }

    Rectangle {
        visible: overlay.lit.width > 0
        x: overlay.lit.x - 2; y: overlay.lit.y - 2
        width: overlay.lit.width + 4; height: overlay.lit.height + 4
        color: "transparent"
        border.color: Cap.video ? Theme.red : Theme.lavender
        border.width: 2
    }

    Item {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => {
            const step = event.modifiers & Qt.ShiftModifier ? 1 : 15, resize = event.modifiers & Qt.AltModifier, ctrl = event.modifiers & Qt.ControlModifier;
            event.accepted = true;
            switch (event.key) {
            case Qt.Key_Escape: Cap.cancel(); break;
            case Qt.Key_Return: case Qt.Key_Enter: overlay.accept("edit"); break;
            case Qt.Key_Left: overlay.shift(-step, 0, resize); break;
            case Qt.Key_Right: overlay.shift(step, 0, resize); break;
            case Qt.Key_Up: overlay.shift(0, -step, resize); break;
            case Qt.Key_Down: overlay.shift(0, step, resize); break;
            case Qt.Key_1: Cap.mode = "area"; break;
            case Qt.Key_2: Cap.mode = "window"; break;
            case Qt.Key_3: Cap.mode = "screen"; break;
            case Qt.Key_V: Cap.video = !Cap.video; break;
            case Qt.Key_C: if (ctrl && !Cap.video) overlay.accept("copy"); break;
            case Qt.Key_S: if (ctrl && !Cap.video) overlay.accept("save"); break;
            case Qt.Key_A: if (ctrl) { Cap.mode = "area"; pick.area = overlay.place; } break;
            default: event.accepted = false;
            }
        }
    }

    MouseArea {
        id: mouse
        objectName: "surface"
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property int grip: -1          // 0-7 clockwise from top left, 8: move, 9: new
        property point from
        property rect before
        readonly property var shapes: [Qt.SizeFDiagCursor, Qt.SizeVerCursor, Qt.SizeBDiagCursor, Qt.SizeHorCursor,
                                       Qt.SizeFDiagCursor, Qt.SizeVerCursor, Qt.SizeBDiagCursor, Qt.SizeHorCursor, Qt.SizeAllCursor, Qt.CrossCursor]
        cursorShape: !overlay.areaMode ? Qt.PointingHandCursor : shapes[pressed && grip >= 0 ? grip : gripAt(mouseX, mouseY)]

        function gripAt(x, y) {
            if (!pick.some)
                return 9;
            const r = overlay.local(pick.area), n = 10, right = r.x + r.width, bottom = r.y + r.height;
            if (x < r.x - n || x > right + n || y < r.y - n || y > bottom + n)
                return 9;
            const l = x < r.x + n / 2, rr = x > right - n / 2, t = y < r.y + n / 2, b = y > bottom - n / 2;
            return t ? (l ? 0 : rr ? 2 : 1) : b ? (l ? 6 : rr ? 4 : 5) : l ? 7 : rr ? 3 : 8;
        }
        function follow(m) {
            const d = overlay.desktop;
            pick.mouse = Qt.point(Math.max(d.x, Math.min(d.x + d.width, m.x + overlay.place.x)), Math.max(d.y, Math.min(d.y + d.height, m.y + overlay.place.y)));
            const s = Cap.screens.find(c => { const g = c.geometry; return pick.mouse.x >= g.x && pick.mouse.x < g.x + g.width && pick.mouse.y >= g.y && pick.mouse.y < g.y + g.height; });
            if (s)
                pick.screen = s.name;
        }
        onEntered: follow({x: mouseX, y: mouseY})
        onPressed: m => {
            follow(m);
            if (m.button === Qt.RightButton) {
                // Right click clears the area, then cancels.
                if (overlay.areaMode && pick.some)
                    pick.area = Qt.rect(0, 0, 0, 0);
                else
                    Cap.cancel();
                return;
            }
            if (!overlay.areaMode)
                return;
            grip = gripAt(m.x, m.y);
            from = pick.mouse;
            before = pick.area;
            pick.dragging = true;
        }
        onPositionChanged: m => {
            follow(m);
            if (!pressed || !pick.dragging)
                return;
            const p = pick.mouse, dx = p.x - from.x, dy = p.y - from.y, d = overlay.desktop, b = before;
            if (grip === 9) {
                pick.area = Qt.rect(Math.min(from.x, p.x), Math.min(from.y, p.y), Math.abs(dx), Math.abs(dy));
            } else if (grip === 8) {
                pick.area = Qt.rect(Math.max(d.x, Math.min(d.x + d.width - b.width, b.x + dx)), Math.max(d.y, Math.min(d.y + d.height - b.height, b.y + dy)), b.width, b.height);
            } else {
                let l = b.x, t = b.y, r = b.x + b.width, u = b.y + b.height;
                if (grip === 0 || grip === 6 || grip === 7) l += dx;
                if (grip >= 2 && grip <= 4) r += dx;
                if (grip <= 2) t += dy;
                if (grip >= 4 && grip <= 6) u += dy;
                pick.area = Qt.rect(Math.min(l, r), Math.min(t, u), Math.abs(r - l), Math.abs(u - t));
            }
        }
        onReleased: m => {
            if (!pick.dragging)
                return;
            pick.dragging = false;
            const fresh = grip === 9;
            grip = -1;
            if (pick.area.width < 3 || pick.area.height < 3)
                pick.area = Qt.rect(0, 0, 0, 0);
            else if (fresh && bar.quick && !Cap.video)
                overlay.accept("edit");
        }
        onClicked: m => { if (!overlay.areaMode && m.button === Qt.LeftButton) overlay.accept("edit"); }
        onDoubleClicked: m => { if (overlay.areaMode && m.button === Qt.LeftButton) overlay.accept("edit"); }
    }

    Repeater {
        model: overlay.areaMode && pick.some && !pick.dragging ? 8 : 0
        Rectangle {
            required property int index
            readonly property rect r: overlay.local(pick.area)
            x: r.x - 6 + ([0, 6, 7].includes(index) ? 0 : [2, 3, 4].includes(index) ? r.width : r.width / 2)
            y: r.y - 6 + (index <= 2 ? 0 : index >= 4 && index <= 6 ? r.height : r.height / 2)
            width: 12; height: 12; radius: 6
            color: Cap.video ? Theme.red : Theme.lavender
            border.color: Theme.crust
            border.width: 2
        }
    }

    // Size or name of what is selected.
    Rectangle {
        visible: overlay.lit.width > 0 && overlay.here
        x: Math.max(8, Math.min(overlay.width - width - 8, overlay.lit.x))
        y: overlay.lit.y >= 42 ? overlay.lit.y - 36 : Math.max(8, overlay.lit.y + 8)
        width: tag.implicitWidth + 24; height: 28; radius: 14
        color: Theme.base
        Glyph {
            id: tag
            anchors.centerIn: parent
            color: Theme.text
            font.pixelSize: 13
            width: Math.min(implicitWidth, 500)
            elide: Text.ElideRight
            text: (Cap.mode === "window" && pick.window ? pick.window.app + "  " : Cap.mode === "screen" ? overlay.modelData.name + "  " : "")
                  + Math.round(overlay.lit.width) + " × " + Math.round(overlay.lit.height)
        }
    }

    Magnifier {
        visible: overlay.areaMode && overlay.here && pick.mouse.x >= 0 && (pick.dragging ? mouse.grip !== 8 : !pick.some) && !barHover.hovered
        at: Qt.point(pick.mouse.x - overlay.place.x, pick.mouse.y - overlay.place.y)
        serial: Cap.serial
        screenArea: Qt.rect(overlay.place.x - overlay.desktop.x, overlay.place.y - overlay.desktop.y, overlay.place.width, overlay.place.height)
        ring: Cap.video ? Theme.red : Theme.lavender
        x: at.x + 24 + width > overlay.width ? at.x - 24 - width : at.x + 24
        y: at.y + 24 + height > overlay.height ? at.y - 24 - height : at.y + 24
    }

    // What to do with the area.
    Rectangle {
        id: actions
        readonly property rect r: overlay.local(pick.area)
        readonly property real below: r.y + r.height + 14
        visible: overlay.areaMode && pick.some && !pick.dragging && r.x + r.width > 0 && r.x < overlay.width && r.y + r.height > 0 && r.y < overlay.height
                 && r.x + r.width / 2 >= 0 && r.x + r.width / 2 < overlay.width
        x: Math.max(8, Math.min(overlay.width - width - 8, r.x + r.width / 2 - width / 2))
        y: below + height < overlay.height - 90 ? below : r.y > height + 56 ? r.y - height - 48 : Math.max(8, Math.min(overlay.height - height - 100, r.y + r.height - height - 14))
        width: choices.implicitWidth + 16
        height: 48
        radius: 24
        color: Theme.base
        border.color: Theme.surface1
        MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons }
        Row {
            id: choices
            anchors.centerIn: parent
            spacing: 4
            Button { visible: !Cap.video; icon: 0xf03eb; text: "Edit"; on: true; tip: "Enter, or double-click"; onClicked: overlay.accept("edit") }
            Button { visible: !Cap.video; icon: 0xf018f; text: "Copy"; tip: "Ctrl+C"; onClicked: overlay.accept("copy") }
            Button { visible: !Cap.video; icon: 0xf0193; text: "Save"; tip: "Ctrl+S"; onClicked: overlay.accept("save") }
            Button { visible: Cap.video; icon: 0xf044a; text: "Record"; on: true; accent: Theme.red; tip: "Enter, or double-click"; onClicked: overlay.accept("edit") }
        }
    }

    OverlayBar {
        id: bar
        // Follows the mouse from screen to screen; out of the way while dragging.
        visible: opacity > 0
        opacity: (overlay.here || (pick.screen === "" && overlay.modelData === Cap.screens[0])) && !pick.dragging ? 1 : 0
        scale: Math.min(1, (overlay.width - 24) / width)
        transformOrigin: Item.Bottom
        Behavior on opacity { NumberAnimation { duration: 90 } }
        anchors { bottom: parent.bottom; bottomMargin: 28; horizontalCenter: parent.horizontalCenter }
        HoverHandler { id: barHover }
    }
}

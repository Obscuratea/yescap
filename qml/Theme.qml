// SPDX-FileCopyrightText: 2026 Obscuratea
// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// Catppuccin Mocha, the same palette as the terminal prompt.
QtObject {
    readonly property color red: "#f38ba8"
    readonly property color peach: "#fab387"
    readonly property color yellow: "#f9e2af"
    readonly property color green: "#a6e3a1"
    readonly property color sapphire: "#74c7ec"
    readonly property color lavender: "#b4befe"
    readonly property color text: "#cdd6f4"
    readonly property color subtext: "#a6adc8"
    readonly property color overlay: "#6c7086"
    readonly property color surface1: "#45475a"
    readonly property color surface0: "#313244"
    readonly property color base: "#1e1e2e"
    readonly property color crust: "#11111b"

    readonly property string font: {
        const have = Qt.fontFamilies();
        return ["JetBrainsMono Nerd Font", "JetBrains Mono"].find(f => have.includes(f)) || Application.font.family;
    }
    readonly property string icons: "yescap icons"   // built in
    readonly property int fontSize: 14

    readonly property int pillHeight: 34
    readonly property int gap: 8        // between pills,
    readonly property int edge: 12      // from the sides of the screen
    readonly property int quick: 140    // animation time, ms
}

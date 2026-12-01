/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Muse.Ui 1.0
import Muse.UiComponents

import MuseScore.AppShell 1.0
import MuseScore.Playback 1.0
import MuseScore.NotationScene 1.0

// COLLAB: Ploq's web editor page. Like the desktop app: a title bar (menus, the score's name in the
// middle) and a toolbar row (Back to Ploq, then the desktop's own Parts / Mixer / Share toolbar and
// the playback controls), the editor below, and the Mixer as a bottom panel (no docks on the web).
// Upstream's page had a Notation/Dev tab bar here instead.
AppWindow {
    id: root

    flags: Qt.FramelessWindowHint

    // COLLAB: phones (upright or sideways) and narrow windows get their own layout (top bar, the score,
    // a touch keypad and bottom bar).
    readonly property bool compact: root.width < 700 || root.height < 500

    InteractiveProvider {
        id: interactiveProvider
        topParent: root

        onRequestedDockPage: function(uri, params) {
            Qt.callLater(interactiveProvider.onPageOpened)
            root.opacity = 1.0 // COLLAB: guiapp.cpp shows the window at 0.01 until the first page loads (desktop: WindowContent.qml)
        }
    }

    WebShellModel {
        id: shell
        Component.onCompleted: shell.load()
    }

    MainWindowTitleProvider {
        id: titleProvider
        Component.onCompleted: titleProvider.load()
    }

    // Title bar: menus on the left, the score's name centred over the whole window (as on desktop).
    Item {
        id: titleBar
        visible: !root.compact
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.compact ? 0 : Math.max(32, appMenuBar.height)

        AppMenuBar {
            id: appMenuBar
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
        }

        StyledTextLabel {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            // never under the menus
            width: Math.min(implicitWidth, Math.max(0, 2 * (parent.width / 2 - appMenuBar.width - 16)))
            text: titleProvider.title + (titleProvider.fileModified ? "*" : "")
            elide: Text.ElideMiddle
        }
    }

    // Toolbar row: Back to Ploq | Parts  Mixer  Share ............ playback controls | Page view
    Item {
        id: toolBarRow
        visible: !root.compact
        anchors.top: titleBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.compact ? 0 : 48

        Row {
            id: leftTools
            anchors.left: parent.left
            anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            FlatButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: IconCode.ARROW_LEFT
                text: qsTrc("appshell", "Back to Ploq")
                orientation: Qt.Horizontal // icon beside the text, like the toolbar's Parts / Mixer / Share
                transparent: true
                toolTipTitle: qsTrc("appshell", "Back to your scores on Ploq")
                onClicked: shell.backToPloq()
            }

            SeparatorLine {} // vertical inside a Row

            NotationToolBar {
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        PlaybackToolBar {
            anchors.left: leftTools.right
            anchors.right: viewModeSeparator.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
        }

        // Page / continuous view: the desktop has this in its status bar, which the page doesn't have.
        SeparatorLine {
            id: viewModeSeparator
            orientation: Qt.Vertical
            anchors.right: viewModeControl.left
            anchors.rightMargin: 6
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: 10
            anchors.bottomMargin: 10
        }

        ViewModeControl {
            id: viewModeControl
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter

            currentViewMode: shell.currentViewMode
            availableViewModeList: shell.availableViewModes

            onChangeCurrentViewModeRequested: function(newViewMode) {
                shell.setViewMode(newViewMode)
            }
        }
    }

    SeparatorLine {
        id: toolBarLine
        visible: !root.compact
        anchors.top: toolBarRow.bottom
    }

    // ---- Phone: top bar (back, the score's name, Share, more) ----
    Rectangle {
        id: mobileTopBar
        visible: root.compact
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.compact ? 52 : 0
        color: ui.theme.backgroundPrimaryColor

        FlatButton {
            id: mobileBack
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 44
            height: 44
            icon: IconCode.ARROW_LEFT
            transparent: true
            toolTipTitle: qsTrc("appshell", "Back to Ploq")
            onClicked: shell.backToPloq()
        }

        StyledTextLabel {
            anchors.left: mobileBack.right
            anchors.right: mobileShare.left
            anchors.leftMargin: 4
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            // the score's name without ".mscz" (and the unsaved-changes star: edits save to the room)
            text: titleProvider.title.replace(/\.mscz\*?$/, "")
            font: ui.theme.largeBodyFont
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignLeft
        }

        FlatButton {
            id: mobileShare
            anchors.right: mobileMore.left
            anchors.verticalCenter: parent.verticalCenter
            width: 44
            height: 44
            icon: IconCode.SHARE_FILE
            transparent: true
            toolTipTitle: qsTrc("appshell", "Share")
            onClicked: shell.dispatch("ploq-share")
        }

        FlatButton {
            id: mobileMore
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 44
            height: 44
            icon: IconCode.MENU_THREE_DOTS
            transparent: true
            toolTipTitle: qsTrc("appshell", "More")
            onClicked: moreMenu.visible = !moreMenu.visible
        }

        SeparatorLine { anchors.bottom: parent.bottom }
    }

    NotationFrame {
        id: notationFrame
        compact: root.compact
        anchors.top: root.compact ? mobileTopBar.bottom : toolBarLine.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: mixerPanel.visible ? mixerPanel.top : (root.compact ? mobileKeypad.top : parent.bottom)
    }

    // ---- Phone: a keypad for what a keyboard would do. Entering notes: the note names, octave up/down,
    // delete. A note selected: semitone and octave up/down, delete. Hidden otherwise. ----
    Rectangle {
        id: mobileKeypad
        readonly property bool shown: root.compact && (shell.noteInput || shell.hasSelection)
        visible: shown
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: mobileBottomBar.top
        height: shown ? 52 : 0
        color: ui.theme.backgroundSecondaryColor

        SeparatorLine { anchors.top: parent.top }

        readonly property var keys: shell.noteInput
            ? [ { t: "C", a: "note-c" }, { t: "D", a: "note-d" }, { t: "E", a: "note-e" }, { t: "F", a: "note-f" },
                { t: "G", a: "note-g" }, { t: "A", a: "note-a" }, { t: "B", a: "note-b" },
                { i: IconCode.ARROW_UP, a: "pitch-up-octave", tip: qsTrc("appshell", "Octave up") },
                { i: IconCode.ARROW_DOWN, a: "pitch-down-octave", tip: qsTrc("appshell", "Octave down") },
                { i: IconCode.DELETE_TANK, a: "action://notation/delete", tip: qsTrc("appshell", "Delete") } ]
            : [ { i: IconCode.ARROW_UP, a: "pitch-up", tip: qsTrc("appshell", "Up a semitone") },
                { i: IconCode.ARROW_DOWN, a: "pitch-down", tip: qsTrc("appshell", "Down a semitone") },
                { t: "8va", a: "pitch-up-octave", tip: qsTrc("appshell", "Octave up") },
                { t: "8vb", a: "pitch-down-octave", tip: qsTrc("appshell", "Octave down") },
                { i: IconCode.DELETE_TANK, a: "action://notation/delete", tip: qsTrc("appshell", "Delete") } ]

        Row {
            id: keyRow
            anchors.fill: parent
            anchors.leftMargin: 4
            anchors.rightMargin: 4
            anchors.topMargin: 5
            anchors.bottomMargin: 5
            spacing: 4

            Repeater {
                model: mobileKeypad.keys
                delegate: Rectangle {
                    id: key
                    required property var modelData
                    width: (keyRow.width - keyRow.spacing * (mobileKeypad.keys.length - 1)) / mobileKeypad.keys.length
                    height: keyRow.height
                    radius: 6
                    color: keyTap.pressed ? ui.theme.accentColor : ui.theme.buttonColor

                    StyledTextLabel {
                        anchors.centerIn: parent
                        visible: key.modelData.t !== undefined
                        text: key.modelData.t || ""
                        font: ui.theme.largeBodyBoldFont
                    }
                    StyledIconLabel {
                        anchors.centerIn: parent
                        visible: key.modelData.i !== undefined
                        iconCode: key.modelData.i || IconCode.NONE
                    }
                    MouseArea {
                        id: keyTap
                        anchors.fill: parent
                        onClicked: shell.dispatch(key.modelData.a)
                    }
                }
            }
        }
    }

    // ---- Phone: bottom bar (undo, redo, then the note input toolbar, scrolling sideways) ----
    Rectangle {
        id: mobileBottomBar
        visible: root.compact
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.compact ? 60 : 0
        color: ui.theme.backgroundPrimaryColor

        SeparatorLine { anchors.top: parent.top }

        Row {
            id: undoRedo
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter

            FlatButton {
                width: 44
                height: 44
                icon: IconCode.UNDO
                transparent: true
                toolTipTitle: qsTrc("appshell", "Undo")
                onClicked: shell.dispatch("action://notation/undo")
            }
            FlatButton {
                width: 44
                height: 44
                icon: IconCode.REDO
                transparent: true
                toolTipTitle: qsTrc("appshell", "Redo")
                onClicked: shell.dispatch("action://notation/redo")
            }
        }

        Rectangle {
            id: undoLine
            anchors.left: undoRedo.right
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 32
            color: ui.theme.strokeColor
        }

        Flickable {
            anchors.left: undoLine.right
            anchors.leftMargin: 4
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            clip: true
            contentWidth: mobileNoteInput.width * mobileNoteInput.scale + 16
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds

            NoteInputBar {
                id: mobileNoteInput
                floating: true // every button at full width; the Flickable scrolls it
                scale: 1.2
                transformOrigin: Item.Left
                y: (parent.height - height) / 2
                x: 0
            }
        }
    }

    // ---- Phone: the "more" menu ----
    MouseArea {
        anchors.fill: parent
        visible: moreMenu.visible
        onClicked: moreMenu.visible = false
    }

    Rectangle {
        id: moreMenu
        visible: false
        anchors.top: mobileTopBar.bottom
        anchors.right: parent.right
        anchors.rightMargin: 8
        width: 240
        height: moreColumn.height + 16
        radius: 8
        color: ui.theme.popupBackgroundColor
        border.width: 1
        border.color: ui.theme.strokeColor

        Column {
            id: moreColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8

            Repeater {
                model: [
                    { text: qsTrc("appshell", "Palettes & properties"), act: "sheet" },
                    { text: qsTrc("appshell", "Parts"), act: "parts" },
                    { text: qsTrc("appshell", "Mixer"), act: "toggle-mixer" },
                    // A switch: on = continuous view (one long line), off = page view.
                    { text: qsTrc("appshell", "Continuous view"), act: "toggle-continuous", toggle: true }
                ]
                delegate: Rectangle {
                    id: moreItem
                    required property var modelData
                    width: moreColumn.width
                    height: 48
                    radius: 4
                    color: moreTap.pressed ? ui.theme.buttonColor : "transparent"

                    StyledTextLabel {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: moreItem.modelData.text
                        font: ui.theme.largeBodyFont
                    }

                    // The switch's state, at the right edge
                    StyledIconLabel {
                        visible: Boolean(moreItem.modelData.toggle) && shell.continuousView
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        iconCode: IconCode.TICK_RIGHT_ANGLE
                    }

                    MouseArea {
                        id: moreTap
                        anchors.fill: parent
                        onClicked: {
                            moreMenu.visible = false
                            if (moreItem.modelData.act === "sheet") {
                                notationFrame.sheetOpen = true
                            } else if (moreItem.modelData.act === "toggle-continuous") {
                                shell.setViewMode(shell.continuousView ? "view-mode-page" : "view-mode-continuous")
                            } else {
                                shell.dispatch(moreItem.modelData.act)
                            }
                        }
                    }
                }
            }
        }
    }

    // A score opened on a phone fits the page's width to the screen.
    Timer {
        id: fitTimer
        interval: 600
        onTriggered: if (root.compact) shell.dispatch("zoom-page-width")
    }
    Connections {
        target: titleProvider
        function onTitleChanged() { fitTimer.restart() }
    }

    // The Mixer: a bottom panel instead of the desktop's dock (toolbar "Mixer" toggles it).
    Rectangle {
        id: mixerPanel
        visible: shell.mixerOpen
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.min(320, root.height * 0.45)
        color: ui.theme.backgroundSecondaryColor

        SeparatorLine { anchors.top: parent.top }

        Item {
            id: mixerHeader
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 36

            StyledTextLabel {
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                text: qsTrc("appshell", "Mixer")
                font: ui.theme.bodyBoldFont
            }

            FlatButton {
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                icon: IconCode.CLOSE_X_ROUNDED
                transparent: true
                toolTipTitle: qsTrc("appshell", "Close the mixer")
                onClicked: shell.mixerOpen = false
            }
        }

        // The mixer's channels come from the audio engine, which the web editor doesn't have yet
        // (no playback): say so instead of showing an empty mixer. Swap in MixerPanel with playback.
        StyledTextLabel {
            anchors.top: mixerHeader.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 24
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
            text: qsTrc("appshell", "The mixer comes with playback, which isn't in the web editor yet. To listen and mix, open the score in the Ploq app.")
        }
    }
}

/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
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

import MuseScore.NotationScene 1.0
import MuseScore.Palette 1.0
import MuseScore.InstrumentsScene 1.0
import MuseScore.Inspector

// COLLAB: Ploq's web editor: on a phone (compact) the note input toolbar moves to the page's bottom
// bar (Main.qml) and the Palettes / Layout / Properties panel becomes a bottom sheet over the score;
// on a wide screen it is upstream's layout (toolbar on top, the panel on the left).
Item {
    id: root

    property bool compact: false
    property bool sheetOpen: false

    Item {
        id: toolbars

        visible: !root.compact
        anchors.left: parent.left
        anchors.right: parent.right
        height: root.compact ? 0 : notToolBar.height

        NoteInputBar {
            id: notToolBar
        }
    }

    NotationView {
        id: notationView
        name: "MainNotationView"

        anchors.top: toolbars.bottom
        anchors.left: root.compact ? parent.left : leftPanel.right
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        isNavigatorVisible: false
        isBraillePanelVisible: false
        isMainView: true
        hideTabPanel: root.compact // one score per page: no tabs on a phone
    }

    // Phone: tapping outside the sheet closes it.
    MouseArea {
        anchors.fill: parent
        visible: root.compact && root.sheetOpen
        onClicked: root.sheetOpen = false
    }

    Rectangle {
        id: leftPanel

        // Wide: a 300 px column on the left. Phone: a sheet over the bottom of the score.
        visible: !root.compact || root.sheetOpen
        x: 0
        y: root.compact ? root.height - height : toolbars.height
        width: root.compact ? root.width : 300
        height: root.compact ? Math.round(root.height * 0.6) : root.height - toolbars.height
        color: ui.theme.backgroundPrimaryColor
        radius: root.compact ? 12 : 0

        // the sheet's top edge: a grab bar and a close button
        Item {
            id: sheetHeader
            visible: root.compact
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: root.compact ? 36 : 0

            Rectangle {
                anchors.centerIn: parent
                width: 40
                height: 4
                radius: 2
                color: ui.theme.strokeColor
            }

            FlatButton {
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                width: 40
                height: 32
                icon: IconCode.CLOSE_X_ROUNDED
                transparent: true
                onClicked: root.sheetOpen = false
            }
        }

        StyledTabBar {
            id: bar
            anchors.top: sheetHeader.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 16

            StyledTabButton {
                text: qsTrc("appshell", "Palettes")
            }
            StyledTabButton {
                text: qsTrc("appshell", "Layout")
            }
            StyledTabButton {
                text:  qsTrc("appshell", "Properties")
            }
        }

        StackLayout {
            anchors.top: bar.bottom
            anchors.topMargin: 8
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            currentIndex: bar.currentIndex

            PalettesPanel {

            }

            LayoutPanel {

            }

            InspectorForm {
                notationView: notationView.paintView
            }
        }

        SeparatorLine {
            visible: root.compact
            anchors.top: parent.top
        }
    }
}

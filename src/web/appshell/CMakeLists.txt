# SPDX-License-Identifier: GPL-3.0-only
# MuseScore-Studio-CLA-applies
#
# MuseScore Studio
# Music Composition & Notation
#
# Copyright (C) 2021 MuseScore Limited and others
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3 as
# published by the Free Software Foundation.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

muse_create_module(appshell)

target_sources(appshell PRIVATE
    appshellmodule.cpp
    appshellmodule.h
    internal/applicationuiactions.cpp
    internal/applicationuiactions.h
    internal/applicationactioncontroller.cpp
    internal/applicationactioncontroller.h
    internal/startupscenario.cpp
    internal/startupscenario.h
    view/appmenumodel.cpp
    view/appmenumodel.h
    view/navigableappmenumodel.cpp
    view/navigableappmenumodel.h
    # COLLAB: Ploq web editor: title bar and page shell (Mixer panel, Back to Ploq)
    view/mainwindowtitleprovider.cpp
    view/mainwindowtitleprovider.h
    view/webshellmodel.cpp
    view/webshellmodel.h
    # COLLAB: notationpagemodel/notationstatusbarmodel left out (unused by the web QML; upstream main 8dde257c0a)
)

# COLLAB: shared with the desktop appshell (4.7.7's web copies had drifted: a second IStartupScenario and
# IAppShellConfiguration under the same names crashed at startup). Same as upstream main fea88707a3.
set(APPSHELL_SRC_DIR ${PROJECT_SOURCE_DIR}/src/appshell)
target_sources(appshell PRIVATE
    ${APPSHELL_SRC_DIR}/iappshellconfiguration.h
    ${APPSHELL_SRC_DIR}/appshelltypes.h
    ${APPSHELL_SRC_DIR}/internal/appshellconfiguration.cpp
    ${APPSHELL_SRC_DIR}/internal/appshellconfiguration.h
    ${APPSHELL_SRC_DIR}/internal/istartupscenario.h
)
target_include_directories(appshell PRIVATE ${APPSHELL_SRC_DIR})

# COLLAB: appshell.qrc serves the QML at :/qt/qml/MuseScore/AppShell/platform/linux/, where
# src/app/internal/guiapp.cpp looks for Main.qml on wasm (4.7.7's web shell predated that path).
qt_add_resources(appshell_rcc appshell.qrc)
target_sources(appshell PRIVATE ${appshell_rcc})

target_link_libraries(appshell PRIVATE
    muse::ui
    muse::uicomponents
    Qt::Quick
)

# we use QKeyMapper to fix https://github.com/musescore/MuseScore/issues/10181
# COLLAB: Qt 6.10 only exposes private headers through the GuiPrivate target (as upstream main does)
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
target_link_libraries(appshell PRIVATE Qt6::GuiPrivate)

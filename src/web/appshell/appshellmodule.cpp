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

#include "appshellmodule.h"

#include <qqml.h>
#include <QFont> // COLLAB: font substitutions (see onInit)
#include <emscripten/val.h> // COLLAB: phone check (see onAllInited)
#include "settings.h"

#include "modularity/ioc.h"

#include "ui/iuiactionsregister.h"
#include "ui/iinteractiveuriregister.h"

#include "internal/applicationuiactions.h"
#include "internal/applicationactioncontroller.h"
#include "appshell/internal/appshellconfiguration.h" // COLLAB: shared desktop configuration
#include "internal/applicationactioncontroller.h"
#include "internal/startupscenario.h"

#include "view/navigableappmenumodel.h"
#include "view/mainwindowtitleprovider.h" // COLLAB: Ploq web editor title bar
#include "view/webshellmodel.h" // COLLAB: Ploq web editor page shell

using namespace mu::appshell;
using namespace muse;
using namespace muse::modularity;
using namespace muse::ui;
using namespace muse::dock;

static void appshell_init_qrc()
{
    Q_INIT_RESOURCE(appshell);
}

std::string AppShellModule::moduleName() const
{
    return "appshell";
}

void AppShellModule::registerExports()
{
    m_applicationActionController = std::make_shared<ApplicationActionController>(iocContext());
    m_applicationUiActions = std::make_shared<ApplicationUiActions>(m_applicationActionController, iocContext());
    m_appShellConfiguration = std::make_shared<AppShellConfiguration>(iocContext());

    ioc()->registerExport<IAppShellConfiguration>(moduleName(), m_appShellConfiguration);
    ioc()->registerExport<IStartupScenario>(moduleName(), new StartupScenario(iocContext()));
}

void AppShellModule::resolveImports()
{
    auto ar = ioc()->resolve<muse::ui::IUiActionsRegister>(moduleName());
    if (ar) {
        ar->reg(m_applicationUiActions);
    }

    auto ir = ioc()->resolve<IInteractiveUriRegister>(moduleName());
    if (ir) {
        ir->registerPageUri(Uri("musescore://notation"));
        ir->registerPageUri(Uri("musescore://devtools"));
    }
}

void AppShellModule::registerResources()
{
    appshell_init_qrc();
}

void AppShellModule::registerUiTypes()
{
    qmlRegisterType<NavigableAppMenuModel>("MuseScore.AppShell", 1, 0, "AppMenuModel"); // COLLAB: page/status bar models dropped (unused)
    qmlRegisterType<MainWindowTitleProvider>("MuseScore.AppShell", 1, 0, "MainWindowTitleProvider"); // COLLAB: Ploq title bar
    qmlRegisterType<WebShellModel>("MuseScore.AppShell", 1, 0, "WebShellModel"); // COLLAB: Ploq page shell
}

void AppShellModule::onPreInit(const IApplication::RunMode& mode)
{
    if (mode == IApplication::RunMode::AudioPluginRegistration) {
        return;
    }

    m_applicationActionController->preInit();
}

void AppShellModule::onInit(const IApplication::RunMode& mode)
{
    if (mode == IApplication::RunMode::AudioPluginRegistration) {
        return;
    }

    m_appShellConfiguration->init();
    m_applicationActionController->init();
    m_applicationUiActions->init();

    // COLLAB: a browser has none of the system fonts scores name (Times New Roman, Arial...), and Qt's
    // fallback for an unknown family was one of the music text fonts MuseScore registers, whose
    // letters are musical shapes ("b" drew a flat, "o" a small circle). Use the bundled free fonts.
    static const char* const serif[] = { "Times New Roman", "Times", "Georgia", "Garamond", "Palatino Linotype",
                                         "Palatino", "Book Antiqua", "Cambria", "Baskerville", "Academico", "serif" };
    static const char* const sans[] = { "Arial", "Helvetica", "Helvetica Neue", "Verdana", "Tahoma", "Calibri",
                                        "Segoe UI", "Trebuchet MS", "Liberation Sans", "DejaVu Sans", "sans-serif" };
    for (const char* f : serif) {
        QFont::insertSubstitution(f, "FreeSerif");
    }
    for (const char* f : sans) {
        QFont::insertSubstitution(f, "FreeSans");
    }
}

void AppShellModule::onAllInited(const IApplication::RunMode& mode)
{
    if (mode == IApplication::RunMode::AudioPluginRegistration) {
        return;
    }

    // COLLAB: phones get palette cells big enough for a finger ("Palette scale", 1 on desktop). Here,
    // after every module registered its settings and before the palettes are built.
    emscripten::val win = emscripten::val::global("window");
    if (win["innerWidth"].as<int>() < 700 || win["innerHeight"].as<int>() < 500) {
        muse::settings()->setSharedValue(muse::Settings::Key("palette", "application/paletteScale"), muse::Val(1.6));
    }
}

void AppShellModule::onDeinit()
{
}

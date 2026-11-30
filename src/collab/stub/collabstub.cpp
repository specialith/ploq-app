// SPDX-License-Identifier: GPL-3.0-only
//
// Ploq with collaboration switched off: the COLLAB: hooks that upstream files
// call (see src/collab/*.h), all doing nothing. See CMakeLists.txt here.

#include "collab/collabhooks.h"
#include "collab/collabmodule.h"
#include "collab/ploqapp.h"
#include "collab/ploqcrashreport.h"

#include <QStringList>

namespace mu::collab {
bool wantsHoverEvents() { return false; }
void localPointerMoved(const muse::PointF&) {}
void localPointerLeft() {}
void paintRemoteCursors(muse::draw::Painter*, QQuickPaintedItem*) {}
void scoreAboutToClose() {}

std::string CollabModule::moduleName() const { return "collab_stub"; }
void CollabModule::registerExports() {}
void CollabModule::resolveImports() {}
void CollabModule::onAllInited(const muse::IApplication::RunMode&) {}
void CollabModule::onDeinit() {}
}

namespace mu::collab::ploq {
QString version() { return QString(); }
void onAppCreated() {}
QStringList firstLaunchNotes() { return {}; }
QString crashDumpFolder() { return QString(); }
void offerCrashReportIfAny(QObject*) {}
}

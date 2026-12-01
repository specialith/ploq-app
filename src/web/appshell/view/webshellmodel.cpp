/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * COLLAB: Ploq's web editor page (not upstream). See webshellmodel.h.
 */
#include "webshellmodel.h"

#ifdef Q_OS_WASM
#include <emscripten/val.h>
#endif

#include "types/translatablestring.h"
#include "log.h"

using namespace mu::appshell;
using namespace mu::notation;
using namespace muse::uicomponents;

// The desktop status bar's choices (upstream NotationStatusBarModel), minus the developer-only float view.
static const std::vector<std::pair<ViewMode, const char*> > VIEW_MODES {
    { ViewMode::PAGE, "view-mode-page" },
    { ViewMode::LINE, "view-mode-continuous" },
    { ViewMode::SYSTEM, "view-mode-single" },
};

WebShellModel::WebShellModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

void WebShellModel::load()
{
    dispatcher()->reg(this, "toggle-mixer", [this]() { setMixerOpen(!m_mixerOpen); });

    globalContext()->currentNotationChanged().onNotify(this, [this]() { followNotation(); });
    followNotation();
}

void WebShellModel::followNotation()
{
    if (m_notation) {
        m_notation->interaction()->selectionChanged().disconnect(this);
        m_notation->interaction()->noteInput()->noteInputStarted().disconnect(this);
        m_notation->interaction()->noteInput()->noteInputEnded().disconnect(this);
        m_notation->viewModeChanged().disconnect(this);
    }
    m_notation = globalContext()->currentNotation();
    if (m_notation) {
        m_notation->viewModeChanged().onNotify(this, [this]() { updateViewModes(); });
        m_notation->interaction()->selectionChanged().onNotify(this, [this]() { updateEditState(); });
        m_notation->interaction()->noteInput()->noteInputStarted().onReceive(this, [this](bool) { updateEditState(); });
        m_notation->interaction()->noteInput()->noteInputEnded().onNotify(this, [this]() { updateEditState(); });
    }
    updateEditState();
    updateViewModes();
}

void WebShellModel::updateViewModes()
{
    qDeleteAll(m_viewModes);
    m_viewModes.clear();
    if (m_notation) {
        const ViewMode current = m_notation->viewMode();
        for (const auto& [mode, code] : VIEW_MODES) {
            MenuItem* item = new MenuItem(actionsRegister()->action(code), this);
            muse::ui::UiActionState state;
            state.enabled = true;
            item->setState(state);
            item->setId(QString::fromLatin1(code));
            item->setSelectable(true);
            item->setSelected(mode == current);
            m_viewModes << item;
        }
    }
    emit viewModeChanged();
}

MenuItem* WebShellModel::currentViewMode() const
{
    if (!m_notation) {
        return nullptr;
    }
    const ViewMode current = m_notation->viewMode();
    for (size_t i = 0; i < VIEW_MODES.size() && i < static_cast<size_t>(m_viewModes.size()); ++i) {
        if (VIEW_MODES[i].first == current) {
            MenuItem* item = m_viewModes.at(static_cast<int>(i));
            if (current == ViewMode::LINE || current == ViewMode::SYSTEM) {
                // As on the desktop: the button says "Continuous view"; horizontal / vertical are in the menu.
                item->setTitle(muse::TranslatableString("notation", "Continuous view"));
            }
            return item;
        }
    }
    return nullptr;
}

QVariantList WebShellModel::availableViewModes() const
{
    QVariantList list;
    for (MenuItem* item : m_viewModes) {
        list << QVariant::fromValue(item);
    }
    return list;
}

bool WebShellModel::continuousView() const
{
    return m_notation && m_notation->viewMode() != ViewMode::PAGE && m_notation->viewMode() != ViewMode::FLOAT;
}

void WebShellModel::setViewMode(const QString& actionCode)
{
    dispatcher()->dispatch(actionCode.toStdString());
}

void WebShellModel::updateEditState()
{
    const bool input = m_notation && m_notation->interaction()->noteInput()->isNoteInputMode();
    const bool sel = m_notation && !m_notation->interaction()->selection()->isNone();
    if (input == m_noteInput && sel == m_hasSelection) {
        return;
    }
    m_noteInput = input;
    m_hasSelection = sel;
    emit editStateChanged();
}

bool WebShellModel::noteInput() const
{
    return m_noteInput;
}

bool WebShellModel::hasSelection() const
{
    return m_hasSelection;
}

void WebShellModel::backToPloq()
{
#ifdef Q_OS_WASM
    // Same origin as the website: its list of scores (it asks the visitor to sign in if needed).
    emscripten::val::global("location").call<void>("assign", std::string("/scores"));
#else
    LOGW() << "backToPloq: only in the web editor";
#endif
}

void WebShellModel::dispatch(const QString& actionCode)
{
    dispatcher()->dispatch(actionCode.toStdString());
}

bool WebShellModel::mixerOpen() const
{
    return m_mixerOpen;
}

void WebShellModel::setMixerOpen(bool open)
{
    if (m_mixerOpen == open) {
        return;
    }
    m_mixerOpen = open;
    emit mixerOpenChanged();
}

/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * COLLAB: Ploq's web editor page (not upstream). See webshellmodel.h.
 */
#include "webshellmodel.h"

#ifdef Q_OS_WASM
#include <emscripten/val.h>
#endif

#include "log.h"

using namespace mu::appshell;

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
    }
    m_notation = globalContext()->currentNotation();
    if (m_notation) {
        m_notation->interaction()->selectionChanged().onNotify(this, [this]() { updateEditState(); });
        m_notation->interaction()->noteInput()->noteInputStarted().onReceive(this, [this](bool) { updateEditState(); });
        m_notation->interaction()->noteInput()->noteInputEnded().onNotify(this, [this]() { updateEditState(); });
    }
    updateEditState();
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

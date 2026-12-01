/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * COLLAB: Ploq's web editor page (not upstream). What the desktop app gets from its dock window and
 * title bar, for the single-page web layout: the Mixer panel's open/closed state (the desktop's
 * "toggle-mixer" action toggles a dock panel; the page has no docks) and "Back to Ploq"; the view mode
 * menu (page / continuous), which the desktop has in its status bar.
 */
#pragma once

#include <QObject>
#include <QVariantList>

#include "async/asyncable.h"
#include "actions/actionable.h"
#include "actions/iactionsdispatcher.h"
#include "modularity/ioc.h"
#include "context/iglobalcontext.h"
#include "notation/inotation.h"
#include "ui/iuiactionsregister.h"
#include "uicomponents/qml/Muse/UiComponents/menuitem.h"

namespace mu::appshell {
class WebShellModel : public QObject, public muse::Contextable, public muse::actions::Actionable, public muse::async::Asyncable
{
    Q_OBJECT

    Q_PROPERTY(bool mixerOpen READ mixerOpen WRITE setMixerOpen NOTIFY mixerOpenChanged)
    Q_PROPERTY(bool noteInput READ noteInput NOTIFY editStateChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY editStateChanged)

    // View mode, for upstream's ViewModeControl (the desktop status bar's "Page view" menu) and the phone menu.
    Q_PROPERTY(muse::uicomponents::MenuItem * currentViewMode READ currentViewMode NOTIFY viewModeChanged)
    Q_PROPERTY(QVariantList availableViewModes READ availableViewModes NOTIFY viewModeChanged)
    Q_PROPERTY(bool continuousView READ continuousView NOTIFY viewModeChanged)

    muse::ContextInject<muse::actions::IActionsDispatcher> dispatcher = { this };
    muse::ContextInject<mu::context::IGlobalContext> globalContext = { this };
    muse::ContextInject<muse::ui::IUiActionsRegister> actionsRegister = { this };

public:
    explicit WebShellModel(QObject* parent = nullptr);

    //! Takes over the actions the desktop handles with its dock window (call once, from QML).
    Q_INVOKABLE void load();

    //! Leaves the editor for the website's list of scores, in this same tab.
    Q_INVOKABLE void backToPloq();

    //! Runs an app action by its code (the phone layout's own buttons: undo, share, zoom...).
    Q_INVOKABLE void dispatch(const QString& actionCode);

    //! For the phone keypad: entering notes, or something selected in the score.
    bool noteInput() const;
    bool hasSelection() const;

    bool mixerOpen() const;
    void setMixerOpen(bool open);

    muse::uicomponents::MenuItem* currentViewMode() const;
    QVariantList availableViewModes() const;
    bool continuousView() const;
    //! An action code from availableViewModes ("view-mode-page", "view-mode-continuous", ...).
    Q_INVOKABLE void setViewMode(const QString& actionCode);

signals:
    void mixerOpenChanged();
    void editStateChanged();
    void viewModeChanged();

private:
    void followNotation();
    void updateEditState();
    void updateViewModes();

    bool m_mixerOpen = false;
    bool m_noteInput = false;
    bool m_hasSelection = false;
    mu::notation::INotationPtr m_notation;
    QList<muse::uicomponents::MenuItem*> m_viewModes;
};
}

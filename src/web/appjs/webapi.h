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
#pragma once

#include "global/async/asyncable.h"

#include "global/modularity/ioc.h"
#include "global/iinteractive.h"
#include "actions/iactionsdispatcher.h"
#include "context/iglobalcontext.h"
#include "audio/main/istartaudiocontroller.h"
#include "audio/main/isoundfontcontroller.h"

namespace mu::appjs {
class WebApi : public muse::async::Asyncable
{
    // COLLAB: (4.7.7) these are per-context services now, not global: resolved in the app's context
    template<typename I> std::shared_ptr<I> get() const { return muse::modularity::ioc(m_ctx)->resolve<I>("appjs"); }
    std::shared_ptr<muse::IInteractive> interactive() const { return get<muse::IInteractive>(); }
    std::shared_ptr<muse::actions::IActionsDispatcher> dispatcher() const { return get<muse::actions::IActionsDispatcher>(); }
    std::shared_ptr<mu::context::IGlobalContext> globalContext() const { return get<mu::context::IGlobalContext>(); }
    std::shared_ptr<muse::audio::IStartAudioController> startAudioController() const { return get<muse::audio::IStartAudioController>(); }
    std::shared_ptr<muse::audio::ISoundFontController> soundFontController() const { return get<muse::audio::ISoundFontController>(); }
    muse::modularity::ContextPtr m_ctx;

public:

    static WebApi* instance();

    void init(const muse::modularity::ContextPtr& ctx); // COLLAB: takes the module context
    void deinit();

    void load(const void* source, unsigned int len);
    void addSoundFont(const std::string& uri);
    void startAudioProcessing();

private:

    WebApi() = default;

    void onProjectSaved(const muse::io::path_t& path, mu::project::SaveMode mode);

    project::INotationProjectPtr m_currentProject;
};
}

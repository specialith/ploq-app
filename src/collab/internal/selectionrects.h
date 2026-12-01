/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Collab fork — share what each person has selected (Phase 4 polish).
 *
 * A selection travels two ways in one message:
 *  - `outlines`: [page, x, y, w, h] per box, relative to the page's top-left, in score units, as in
 *    the layout of whoever selected it. Apps from before anchors draw these; they're right only for
 *    someone in the same view mode (page / continuous).
 *  - a view-independent form (scoreanchor.h): `range` [startTick, endTick, staffStart, staffEnd]
 *    for a range selection, which each side draws as one box per line of its own layout, or `boxes`
 *    [tick, staff, dx, dy, w, h] per selected item (an anchored top-left corner and a size).
 */
#pragma once

#include <QJsonObject>

namespace mu::engraving {
class Score;
}

namespace mu::collab {
//! `outlines` plus `range` or `boxes` (see above); the caller adds type and colour.
QJsonObject selectionFields(const engraving::Score* score);
}

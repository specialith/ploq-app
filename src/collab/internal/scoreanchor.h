/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Collab fork — spots on the score that mean the same in every view mode.
 *
 * Page view, continuous view and single page lay the same music out on different pages and
 * lines, and each person picks their own, so "page 1, 300 units across" (what cursors and
 * selections travelled as up to 1.0.10) is somewhere else for someone in another view: a
 * collaborator in continuous view saw your pointer over empty paper while you were on a note.
 * An anchor names the music instead: a chord/rest column (by tick) and a staff, plus an offset
 * from them in score units, and each side finds that column and staff in its own layout.
 *
 * Messages still carry the page + position too, for apps from before anchors.
 */
#pragma once

#include <utility>
#include <vector>

#include <QJsonArray>

#include "draw/types/geometry.h"

namespace mu::engraving {
class Score;
class System;
}

namespace mu::collab {
struct ScoreAnchor {
    //! The chord/rest column's tick. -1: no music near the spot (a page with only a title, say):
    //! then `staff` is the page index and `d` the spot relative to that page's top-left corner.
    int tick = -1;
    int staff = -1;
    //! x: how far along from this column to the next one on the line (0 = on the column, 0.5 = halfway,
    //! negative = before it), so it scales with each layout's spacing: a whole-measure rest sits in the
    //! middle of its measure, which is twice as wide in page view as in continuous view.
    //! y: offset from the staff's top line, score units.
    muse::PointF d;

    bool isMusic() const { return tick >= 0; }
    bool valid() const { return staff >= 0; }
    bool operator==(const ScoreAnchor& o) const { return tick == o.tick && staff == o.staff && d == o.d; }
};

//! The anchor for a spot on the canvas (score units), in `score`'s current layout. `hint`: the
//! line of music the spot belongs to, when known (a selected element's own system).
ScoreAnchor anchorAt(const engraving::Score* score, const muse::PointF& canvasPos, const engraving::System* hint = nullptr);

//! Where `anchor` is in `score`'s current layout: page index + spot relative to that page.
//! False when it isn't laid out here (a page that doesn't exist, a tick past the end).
bool resolveAnchor(const engraving::Score* score, const ScoreAnchor& anchor, int& page, muse::PointF& pagePos);

//! A range selection (ticks [startTick, endTick), staves [staffStart, staffEnd)) drawn as one box
//! per line of music, in `score`'s current layout: page index + box relative to the page.
std::vector<std::pair<int, muse::RectF> > rangeBoxes(const engraving::Score* score, int startTick, int endTick, int staffStart,
                                                    int staffEnd);

//! On the wire: tick, staff, x, y (see `d`; x rounded to 0.001, y to 0.1).
void appendAnchor(QJsonArray& out, const ScoreAnchor& anchor);
//! Four values from `at`; false if they aren't a usable anchor.
bool readAnchor(const QJsonArray& in, int at, ScoreAnchor& anchor);
}

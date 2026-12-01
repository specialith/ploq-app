/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Collab fork — spots on the score that mean the same in every view mode.
 */
#include "scoreanchor.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

#include "engraving/dom/measure.h"
#include "engraving/dom/page.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/system.h"

using namespace mu::engraving;
using namespace muse;

namespace mu::collab {
static constexpr double MAX_OFFSET = 1e6;   // score units; same bound as page coordinates
static constexpr int MAX_TICK = 1000000000; // far past any real score (480 ticks a quarter note)
static constexpr int MAX_STAFF = 100000;    // also a page index, for spots away from the music
static constexpr int MAX_RANGE_MEASURES = 5000;

static double round1(double v)
{
    return std::round(v * 10) / 10;
}

static double round3(double v)
{
    return std::round(v * 1000) / 1000;
}

static double gap(double v, double lo, double hi)
{
    return std::max({ lo - v, 0.0, v - hi });
}

//! The page under `p`, or the nearest one when between pages.
static const Page* pageNear(const Score* score, const PointF& p)
{
    const Page* best = nullptr;
    double bestD = std::numeric_limits<double>::max();
    for (const Page* page : score->pages()) {
        const RectF r = page->ldata()->bbox().translated(page->pos());
        const double dx = gap(p.x(), r.left(), r.right());
        const double dy = gap(p.y(), r.top(), r.bottom());
        const double d = dx * dx + dy * dy;
        if (d < bestD) {
            bestD = d;
            best = page;
        }
    }
    return best;
}

static const Segment* firstColumn(const System* system)
{
    for (const MeasureBase* mb : system->measures()) {
        if (mb->isMeasure()) {
            if (const Segment* s = toMeasure(mb)->first(SegmentType::ChordRest)) {
                return s;
            }
        }
    }
    return nullptr;
}

static const Segment* columnAt(const Measure* m, const Fraction& tick)
{
    for (const Segment* s = m->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
        if (s->tick() == tick) {
            return s;
        }
    }
    return nullptr;
}

//! From `column` to the next chord/rest column on its line (or to the line's end, for the last one).
static double spanOf(const Segment* column)
{
    const double x = column->canvasPos().x();
    const Measure* m = column->measure();
    const System* system = m->system();
    double span = 0.0;
    if (const Segment* n = column->next(SegmentType::ChordRest)) {
        span = n->canvasPos().x() - x;
    } else {
        span = m->canvasPos().x() + m->width() - x;
        for (const MeasureBase* mb = m->nextMM(); mb && mb->system() == system; mb = mb->nextMM()) {
            if (mb->isMeasure()) {
                if (const Segment* n = toMeasure(mb)->first(SegmentType::ChordRest)) {
                    span = n->canvasPos().x() - x;
                    break;
                }
            }
        }
    }
    return span > 0.01 ? span : 1.0;
}

static bool staffShown(const System* system, size_t idx)
{
    const SysStaff* s = system->staff(idx);
    return s && s->show();
}

//! `wanted` if it is shown on this line, else the nearest staff that is (page view can hide empty
//! staves that continuous view shows). -1 if none is.
static int shownStaffNear(const System* system, int wanted)
{
    const int n = static_cast<int>(system->staves().size());
    if (n == 0) {
        return -1;
    }
    wanted = std::clamp(wanted, 0, n - 1);
    for (int step = 0; step < n; ++step) {
        if (wanted + step < n && staffShown(system, wanted + step)) {
            return wanted + step;
        }
        if (wanted - step >= 0 && staffShown(system, wanted - step)) {
            return wanted - step;
        }
    }
    return -1;
}

ScoreAnchor anchorAt(const Score* score, const PointF& p, const System* hint)
{
    ScoreAnchor a;
    if (!score) {
        return a;
    }
    const Page* page = (hint && hint->page()) ? hint->page() : pageNear(score, p);
    if (!page) {
        return a;
    }
    // Fallback: the spot on its page (no music to tie it to).
    a.staff = static_cast<int>(score->pageIdx(page));
    a.d = PointF(round1(p.x() - page->pos().x()), round1(p.y() - page->pos().y()));

    // The line of music: the hint, else the nearest one on the page that has notes or rests.
    const System* system = (hint && firstColumn(hint)) ? hint : nullptr;
    if (!system) {
        double bestD = std::numeric_limits<double>::max();
        for (const System* s : page->systems()) {
            if (!firstColumn(s)) {
                continue; // a frame (title, text): nothing to point at in continuous view
            }
            const RectF r = s->canvasBoundingRect();
            const double d = gap(p.y(), r.top(), r.bottom());
            if (d < bestD) {
                bestD = d;
                system = s;
            }
        }
    }
    if (!system) {
        return a;
    }

    // The staff: the shown one nearest the spot.
    int staff = -1;
    double bestD = std::numeric_limits<double>::max();
    for (size_t i = 0; i < system->staves().size(); ++i) {
        if (!staffShown(system, i)) {
            continue;
        }
        const double top = system->staffCanvasYpage(i);
        const double d = gap(p.y(), top, top + system->staff(i)->bbox().height());
        if (d < bestD) {
            bestD = d;
            staff = static_cast<int>(i);
        }
    }
    if (staff < 0) {
        return a;
    }

    // The column: the last chord/rest column at or left of the spot on this line (the first one if
    // the spot is before it: clef, key and time signature), and how far along to the next one.
    const Segment* column = nullptr;
    for (const MeasureBase* mb : system->measures()) {
        if (!mb->isMeasure()) {
            continue;
        }
        for (const Segment* s = toMeasure(mb)->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
            if (!column || s->canvasPos().x() <= p.x()) {
                column = s;
            }
        }
    }
    if (!column) {
        return a;
    }

    a.tick = column->tick().ticks();
    a.staff = staff;
    a.d = PointF(round3((p.x() - column->canvasPos().x()) / spanOf(column)), round1(p.y() - system->staffCanvasYpage(staff)));
    return a;
}

bool resolveAnchor(const Score* score, const ScoreAnchor& a, int& page, PointF& pagePos)
{
    if (!score || !a.valid()) {
        return false;
    }
    const std::vector<Page*>& pages = score->pages();
    if (!a.isMusic()) {
        if (static_cast<size_t>(a.staff) >= pages.size()) {
            return false;
        }
        page = a.staff;
        pagePos = a.d;
        return true;
    }

    // Multimeasure rests: a tick inside one finds the rest (the sender anchored to what it saw).
    const Segment* column = score->tick2segment(Fraction::fromTicks(a.tick), true, SegmentType::ChordRest, true);
    const System* system = column ? column->system() : nullptr;
    const Page* pg = system ? system->page() : nullptr;
    if (!pg) {
        return false;
    }
    const int staff = shownStaffNear(system, a.staff);
    if (staff < 0) {
        return false;
    }
    const PointF canvas(column->canvasPos().x() + a.d.x() * spanOf(column), system->staffCanvasYpage(staff) + a.d.y());
    page = static_cast<int>(score->pageIdx(pg));
    pagePos = canvas - pg->pos();
    return page >= 0 && static_cast<size_t>(page) < pages.size();
}

std::vector<std::pair<int, RectF> > rangeBoxes(const Score* score, int startTick, int endTick, int staffStart, int staffEnd)
{
    std::vector<std::pair<int, RectF> > out;
    if (!score || startTick < 0 || endTick <= startTick || staffStart < 0 || staffEnd <= staffStart) {
        return out;
    }
    const Fraction start = Fraction::fromTicks(startTick);
    const Fraction end = Fraction::fromTicks(endTick);

    // One box per line: the selected measures (or parts of them) across the selected staves.
    std::map<const System*, RectF> perSystem;
    std::vector<const System*> order;
    int count = 0;
    for (const Measure* m = score->tick2measureMM(start); m && m->tick() < end && count < MAX_RANGE_MEASURES;
         m = m->nextMeasureMM(), ++count) {
        const System* system = m->system();
        if (!system || !system->page()) {
            continue;
        }
        int first = -1;
        int last = -1;
        for (int i = staffStart; i < staffEnd && static_cast<size_t>(i) < system->staves().size(); ++i) {
            if (staffShown(system, i)) {
                first = first < 0 ? i : first;
                last = i;
            }
        }
        if (first < 0) {
            continue;
        }
        double x0 = m->canvasPos().x();
        double x1 = x0 + m->width();
        const double pad = score->style().spatium() * 0.5;
        if (start > m->tick()) {
            if (const Segment* s = columnAt(m, start)) {
                x0 = s->canvasPos().x() - pad;
            }
        }
        if (end < m->endTick()) {
            if (const Segment* s = columnAt(m, end)) {
                x1 = s->canvasPos().x() - pad;
            }
        }
        const double y0 = system->staffCanvasYpage(first);
        const double y1 = system->staffCanvasYpage(last) + system->staff(last)->bbox().height();
        if (x1 <= x0) {
            continue;
        }
        const RectF r(x0, y0, x1 - x0, y1 - y0);
        auto it = perSystem.find(system);
        if (it == perSystem.end()) {
            perSystem.emplace(system, r);
            order.push_back(system);
        } else {
            it->second = it->second.united(r);
        }
    }
    for (const System* system : order) {
        const Page* pg = system->page();
        out.emplace_back(static_cast<int>(score->pageIdx(pg)), perSystem[system].translated(-pg->pos()));
    }
    return out;
}

void appendAnchor(QJsonArray& out, const ScoreAnchor& a)
{
    out.append(a.tick);
    out.append(a.staff);
    out.append(a.isMusic() ? round3(a.d.x()) : round1(a.d.x()));
    out.append(round1(a.d.y()));
}

bool readAnchor(const QJsonArray& in, int at, ScoreAnchor& a)
{
    if (at < 0 || at + 3 >= in.size()) {
        return false;
    }
    const QJsonValue t = in.at(at), s = in.at(at + 1), x = in.at(at + 2), y = in.at(at + 3);
    if (!t.isDouble() || !s.isDouble() || !x.isDouble() || !y.isDouble()) {
        return false;
    }
    const double tv = t.toDouble(), sv = s.toDouble(), xv = x.toDouble(), yv = y.toDouble();
    if (!std::isfinite(xv) || !std::isfinite(yv) || std::abs(xv) > MAX_OFFSET || std::abs(yv) > MAX_OFFSET
        || tv != std::floor(tv) || tv < -1 || tv > MAX_TICK || sv != std::floor(sv) || sv < 0 || sv > MAX_STAFF) {
        return false;
    }
    a.tick = static_cast<int>(tv);
    a.staff = static_cast<int>(sv);
    a.d = PointF(xv, yv);
    return true;
}
}

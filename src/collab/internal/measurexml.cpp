/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Collab fork — measure-level XML snapshots.
 */
#include "measurexml.h"

#include <algorithm>
#include <charconv>
#include <list>
#include <climits>
#include <set>
#include <utility>

#include <QCryptographicHash>
#include <QStringList>
#include <QXmlStreamReader>

#include "engraving/dom/part.h"
#include "engraving/dom/staff.h"

#include "engraving/dom/chord.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/score.h"
#include "engraving/dom/note.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/excerpt.h"
#include "engraving/editing/addremoveelement.h"
#include "engraving/dom/select.h"
#include "engraving/dom/selectionfilter.h"
#include "engraving/rw/xmlreader.h"

#include "log.h"

using namespace mu::engraving;

namespace mu::collab {
static MeasureRange wholeScore(Score* score)
{
    MeasureRange r;
    Measure* first = score->firstMeasure();
    Measure* last = score->lastMeasure();
    if (!first || !last) {
        return r;
    }
    r.tickFrom = first->tick().ticks();
    r.tickTo = last->endTick().ticks();
    r.staffFrom = 0;
    r.staffTo = score->nstaves();
    return r;
}

//! The full-score staff an object belongs to. Edits also change the linked copies in the parts, and a
//! part counts its staves from 0: read as full-score staves, a cello edit claimed every staff from the
//! flute down, so it rewrote (and cut the slurs of) staves nobody touched.
static staff_idx_t fullScoreStaff(Score* score, const EngravingItem* item)
{
    if (item->score() == score) {
        return item->staffIdx();
    }
    const Staff* staff = item->staff();
    const Staff* main = staff ? staff->findLinkedInScore(score) : nullptr;
    return main ? main->idx() : muse::nidx;
}

MeasureRange measureRangeForChanges(Score* score, const ScoreChanges& changes)
{
    int minTick = INT_MAX;
    int maxTick = -1;
    staff_idx_t minStaff = muse::nidx;
    staff_idx_t maxStaff = 0;

    auto addTick = [&](int t) {
        if (t >= 0) {
            minTick = std::min(minTick, t);
            maxTick = std::max(maxTick, t);
        }
    };
    auto addStaff = [&](staff_idx_t s) {
        if (s != muse::nidx && s < score->nstaves()) {
            minStaff = (minStaff == muse::nidx) ? s : std::min(minStaff, s);
            maxStaff = std::max(maxStaff, s);
        }
    };

    // The edit's own range (can be -1 / nidx, e.g. after undo — see notes).
    addTick(changes.tickFrom);
    addTick(changes.tickTo);

    // Plus every object the edit touched — reliable for edits and undo/redo.
    // Staves come only from objects that live on a staff (notes, chords,
    // rests, ...). Bar-wide bookkeeping objects - the measure, its time
    // segments, systems, pages - report staff 0 even when you edited the
    // bottom staff, which made a snare edit look like it touched the flute
    // staff above and collide with someone else's lock there.
    for (const auto& pair : changes.changedObjects) {
        if (!pair.first || !pair.first->isEngravingItem()) {
            continue;
        }
        const EngravingItem* item = toEngravingItem(pair.first);
        addTick(item->tick().ticks());
        const bool barWide = item->isMeasureBase() || item->isSegment() || item->isSystem() || item->isPage();
        if (!barWide && item->track() != muse::nidx) {
            addStaff(fullScoreStaff(score, item));
        }
    }

    // No staff-bound object at all: fall back to the command's own staff
    // range (and, below, to all staves if that's unknown too).
    if (minStaff == muse::nidx) {
        addStaff(changes.staffIdxFrom);
        addStaff(changes.staffIdxTo);
    }

    if (maxTick < 0) {
        return wholeScore(score);
    }

    Measure* m1 = score->tick2measure(Fraction::fromTicks(minTick));
    Measure* m2 = score->tick2measure(Fraction::fromTicks(maxTick));
    if (!m1) {
        m1 = score->firstMeasure();
    }
    if (!m2) {
        m2 = score->lastMeasure();
    }
    if (!m1 || !m2) {
        return MeasureRange();
    }

    MeasureRange r;
    r.tickFrom = m1->tick().ticks();
    r.tickTo = std::max(m1->endTick().ticks(), m2->endTick().ticks());
    if (minStaff == muse::nidx) {
        r.staffFrom = 0;
        r.staffTo = score->nstaves();
    } else {
        r.staffFrom = minStaff;
        r.staffTo = std::min(maxStaff + 1, score->nstaves());
    }
    extendOverTiesAndSlurs(score, r);
    return r;
}

//! Widen r so no tie, slur or other line crosses its edges. The receiver clears and
//! re-pastes the measures in the range: a tie to a note outside it was dropped there
//! (edit a measure where a tie starts -> everyone else lost the tie), and so was a slur
//! (the copy only carries lines wholly inside the range, while clearing the measures
//! deletes every slur that starts or ends in them); other lines got cut short. Repeats
//! until stable so whole tie chains and overlapping lines come along.
void extendOverTiesAndSlurs(Score* score, MeasureRange& r)
{
    for (int pass = 0; pass < 64; ++pass) {
        int from = r.tickFrom;
        int to = r.tickTo;
        for (Measure* m = score->tick2measure(Fraction::fromTicks(r.tickFrom)); m && m->tick().ticks() < r.tickTo;
             m = m->nextMeasure()) {
            for (Segment* s = m->first(SegmentType::ChordRest); s; s = s->next(SegmentType::ChordRest)) {
                for (staff_idx_t staff = r.staffFrom; staff < r.staffTo; ++staff) {
                    for (voice_idx_t v = 0; v < VOICES; ++v) {
                        EngravingItem* e = s->element(staff * VOICES + v);
                        if (!e || !e->isChord()) {
                            continue;
                        }
                        for (const Note* n : toChord(e)->notes()) {
                            if (n->tieFor() && n->tieFor()->endNote()) {
                                const Measure* em = n->tieFor()->endNote()->chord()->measure();
                                to = std::max(to, em->endTick().ticks());
                            }
                            if (n->tieBack() && n->tieBack()->startNote()) {
                                const Measure* sm = n->tieBack()->startNote()->chord()->measure();
                                from = std::min(from, sm->tick().ticks());
                            }
                        }
                    }
                }
            }
        }
        // Slurs and every other line on these staves (8va, hairpins, pedal, glissandi...): one reaching
        // outside was cut short on paste (an 8va ending inside the range then ended at its first barline).
        // Not lines that belong to the whole system (voltas...): they'd drag every edit on the top staff along.
        for (const auto& i : score->spannerMap().findOverlapping(r.tickFrom, r.tickTo - 1)) {
            const Spanner* sp = i.value;
            if (sp->isTie() || sp->systemFlag()) {
                continue;
            }
            const staff_idx_t s1 = sp->staffIdx();
            const staff_idx_t s2 = track2staff(sp->effectiveTrack2());
            if (!((s1 >= r.staffFrom && s1 < r.staffTo) || (s2 >= r.staffFrom && s2 < r.staffTo))) {
                continue;
            }
            if (const Measure* sm = score->tick2measure(sp->tick())) {
                from = std::min(from, sm->tick().ticks());
            }
            if (const Measure* em = score->tick2measure(sp->tick2())) {
                to = std::max(to, em->endTick().ticks());
            }
        }
        if (from == r.tickFrom && to == r.tickTo) {
            return;
        }
        r.tickFrom = from;
        r.tickTo = to;
    }
}

QByteArray writeMeasures(Score* score, const MeasureRange& range)
{
    IF_ASSERT_FAILED(score && range.isValid() && range.staffTo <= score->nstaves()) {
        return QByteArray();
    }

    Measure* first = score->tick2measure(Fraction::fromTicks(range.tickFrom));
    Measure* last = score->tick2measure(Fraction::fromTicks(range.tickTo - 1));
    if (!first || !last) {
        return QByteArray();
    }

    Segment* startSeg = first->first(SegmentType::ChordRest);
    Measure* afterLast = last->nextMeasure();
    Segment* endSeg = afterLast ? afterLast->first(SegmentType::ChordRest) : nullptr;
    if (!startSeg) {
        return QByteArray();
    }

    // Build a throwaway range selection and reuse upstream's copy writer
    // (Selection::mimeData -> staffMimeData for a range). Building it flags
    // "selection changed" on the score, and the writer honours the user's
    // selection filter — undo both.
    const bool selectionChangedFlag = score->selectionChanged();
    const SelectionFilter userFilter = score->selectionFilter();
    score->selectionFilter() = SelectionFilter(); // default = let everything through

    Selection sel(score);
    sel.setRange(startSeg, endSeg, range.staffFrom, range.staffTo);

    // The writer also asks the *score's* selection about multi-note chords
    // (WriteContext::canWriteNoteIdx), which asserts unless it is a range.
    // Briefly install ours as the score's selection object — a plain object
    // swap, no redraw or element "selected" flags touched — then put the
    // user's back.
    const Selection userSelection = score->selection();
    score->selection() = sel;
    const muse::ByteArray data = sel.mimeData();
    score->selection() = userSelection;

    score->selectionFilter() = userFilter;
    score->setSelectionChanged(selectionChangedFlag);

    return data.toQByteArray();
}

QByteArray scoreStructure(const Score* score)
{
    if (!score) {
        return QByteArray();
    }
    // Hashed as it goes: this runs after every edit, and building one string with a few small
    // temporary strings per measure x staff made thousands of allocations a time on big scores.
    // (Only ever compared with itself in this process, so the exact format doesn't matter.)
    QCryptographicHash h(QCryptographicHash::Sha1);
    char buf[24];
    auto addInt = [&](long long v, char sep) {
        char* end = std::to_chars(buf, buf + sizeof(buf) - 1, v).ptr;
        *end++ = sep;
        h.addData(QByteArrayView(buf, end - buf));
    };
    addInt(static_cast<long long>(score->nstaves()), '|');
    addInt(static_cast<long long>(score->nmeasures()), '|');
    for (const Part* part : score->parts()) {
        h.addData(part->instrumentId().toQString().toUtf8());
        h.addData(QByteArrayView(":"));
        h.addData(part->partName().toQString().toUtf8());
        h.addData(QByteArrayView(":"));
        addInt(static_cast<long long>(part->nstaves()), ';');
    }
    const staff_idx_t nstaves = score->nstaves();
    for (const Measure* m = score->firstMeasure(); m; m = m->nextMeasure()) {
        h.addData(QByteArrayView("|"));
        addInt(m->timesig().numerator(), '/');
        addInt(m->timesig().denominator(), 'k');
        for (staff_idx_t i = 0; i < nstaves; ++i) {
            addInt(static_cast<int>(score->staff(i)->key(m->tick())), 'k');
        }
    }
    return h.result().toHex();
}

//! Does the <StaffList> describe exactly `range`? The message's range is what
//! the server checked against locks; the XML carries its own start staff,
//! staff count, staff ids and length, and pasteStaff follows those. If they
//! disagreed, a member could claim one area and write into another (e.g.
//! someone else's locked measures), so anything that doesn't match is refused.
static bool xmlMatchesRange(const QByteArray& xml, const MeasureRange& range)
{
    QXmlStreamReader r(xml);
    int staffLists = 0;
    bool ok = true;
    while (!r.atEnd() && ok) {
        r.readNext();
        if (!r.isStartElement()) {
            continue;
        }
        if (r.name() == u"StaffList") {
            ++staffLists;
            const auto a = r.attributes();
            bool okStaff = false;
            bool okStaves = false;
            const int staff = a.value(u"staff").toInt(&okStaff);
            const int staves = a.value(u"staves").toInt(&okStaves);
            const int len = Fraction::fromString(muse::String::fromQString(a.value(u"len").toString())).ticks();
            ok = okStaff && okStaves && staff == static_cast<int>(range.staffFrom)
                 && staves == static_cast<int>(range.staffTo - range.staffFrom)
                 && len == range.tickTo - range.tickFrom;
        } else if (r.name() == u"Staff") {
            bool okId = false;
            const int id = r.attributes().value(u"id").toInt(&okId);
            ok = okId && id >= static_cast<int>(range.staffFrom) && id < static_cast<int>(range.staffTo);
        }
    }
    return ok && staffLists == 1 && !r.hasError();
}

//! Everything in the XML that says WHERE content lands must stay inside the staves the message claims.
//! The paste code (Read460::pasteStaff) trusts these values and only guards them with asserts, which release
//! builds compile out: a voice id >= 4 wrote past a stack array, and a <location>, <track> or <track2> could
//! point past the score's tracks (out-of-bounds writes, or writes into someone else's staves). Room members
//! are not trusted, so anything outside the claimed range refuses the whole edit.
static bool xmlPositionsStayInRange(const QByteArray& xml, const MeasureRange& range)
{
    const int firstTrack = static_cast<int>(range.staffFrom * VOICES);
    const int endTrack = static_cast<int>(range.staffTo * VOICES);
    QXmlStreamReader r(xml);
    int staff = -1;
    int voice = 0;
    auto readInt = [&r](bool* ok) { return r.readElementText().trimmed().toInt(ok); };
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement()) {
            continue;
        }
        const auto name = r.name();
        bool ok = true;
        if (name == u"Staff") {
            staff = r.attributes().value(u"id").toInt(&ok); // checked against the range by xmlMatchesRange
            voice = 0;
        } else if (name == u"voiceOffset") {
            // <voiceOffset><voice id="N">: N indexes a VOICES-sized array in pasteStaff. Only these: a
            // <voice> elsewhere is something else (a drum's voice inside an instrument change's drumset),
            // and refusing those threw away every edit that covered a percussion instrument change.
            while (r.readNextStartElement()) {
                if (r.name() == u"voice") {
                    const int id = r.attributes().value(u"id").toInt(&ok);
                    if (!ok || id < 0 || id >= static_cast<int>(VOICES)) {
                        return false;
                    }
                }
                r.skipCurrentElement();
            }
        } else if (name == u"location") {
            // Relative: <staves> and <voices> move the paste position from the current staff/voice.
            int dStaff = 0;
            int dVoice = 0;
            while (r.readNextStartElement()) {
                if (r.name() == u"staves") {
                    dStaff = readInt(&ok);
                } else if (r.name() == u"voices") {
                    dVoice = readInt(&ok);
                } else {
                    r.skipCurrentElement();
                }
                if (!ok) {
                    return false;
                }
            }
            voice += dVoice;
            if (dStaff != 0 || voice < 0 || voice >= static_cast<int>(VOICES)) {
                return false; // a measure copy never leaves its <Staff>
            }
        } else if (name == u"track") {
            const int t = readInt(&ok);
            if (!ok || staff < 0 || t < staff * static_cast<int>(VOICES) || t >= (staff + 1) * static_cast<int>(VOICES)) {
                return false;
            }
        } else if (name == u"track2") {
            const int t = readInt(&ok);
            if (!ok || t < firstTrack || t >= endTrack) {
                return false;
            }
        }
    }
    return !r.hasError();
}

//! Which (staff, voice) pairs carry content in a <StaffList> document.
static std::set<std::pair<int, int> > voicesInXml(const QByteArray& xml)
{
    std::set<std::pair<int, int> > present;
    QXmlStreamReader r(xml);
    int staff = -1;
    while (!r.atEnd()) {
        r.readNext();
        if (!r.isStartElement()) {
            continue;
        }
        if (r.name() == u"Staff") {
            staff = r.attributes().value(u"id").toInt();
        } else if (r.name() == u"voiceOffset" && staff >= 0) {
            while (r.readNextStartElement()) { // only these <voice>s name voices (see xmlPositionsStayInRange)
                if (r.name() == u"voice") {
                    present.insert({ staff, r.attributes().value(u"id").toInt() });
                }
                r.skipCurrentElement();
            }
        }
    }
    return present;
}

static void linkPartTies(Score* score, const MeasureRange& range);

bool applyMeasures(Score* score, const MeasureRange& range, const QByteArray& xml)
{
    IF_ASSERT_FAILED(score && range.isValid()) {
        return false;
    }
    if (range.staffTo > score->nstaves()) {
        LOGW() << "collab: incoming staves " << range.staffFrom << "-" << range.staffTo
               << " but this score has " << score->nstaves();
        return false;
    }

    const Fraction tickFrom = Fraction::fromTicks(range.tickFrom);
    const Fraction len = Fraction::fromTicks(range.tickTo - range.tickFrom);

    // The range comes from someone else: it must be whole measures that exist
    // in *this* score before we hand anything to the paste code.
    const Measure* firstM = score->tick2measure(tickFrom);
    const Measure* lastM = score->lastMeasure();
    if (!firstM || firstM->tick() != tickFrom || !lastM || range.tickTo > lastM->endTick().ticks()) {
        LOGW() << "collab: incoming ticks " << range.tickFrom << "-" << range.tickTo
               << " don't match this score's measures (scores out of sync?)";
        return false;
    }
    if (!xml.startsWith("<?xml") || !xml.contains("<StaffList")) {
        LOGW() << "collab: incoming edit is not a StaffList document";
        return false;
    }
    if (!xmlMatchesRange(xml, range)) {
        LOGW() << "collab: incoming edit's XML doesn't match the measures/staves it claims; ignored";
        return false;
    }
    if (!xmlPositionsStayInRange(xml, range)) {
        LOGW() << "collab: incoming edit's XML points outside the staves it claims; ignored";
        return false;
    }

    Segment* dst = score->tick2segment(tickFrom, true, SegmentType::ChordRest);
    if (!dst) {
        LOGW() << "collab: no measure at tick " << range.tickFrom << " (scores out of sync?)";
        return false;
    }

    // 1. Paste. For every voice present in the XML, pasteStaff first clears
    //    that voice in the range (makeGap1), then reads the content in.
    XmlReader reader(xml);
    if (!score->pasteStaff(reader, dst, range.staffFrom)) {
        LOGW() << "collab: pasteStaff failed";
        return false;
    }

    // 2. pasteStaff leaves voices that are empty in the XML untouched, so a
    //    voice the other person emptied would survive here. Clear those.
    const std::set<std::pair<int, int> > present = voicesInXml(xml);
    for (staff_idx_t staff = range.staffFrom; staff < range.staffTo; ++staff) {
        Fraction offsets[VOICES];
        bool anyToClear = false;
        for (voice_idx_t v = 0; v < VOICES; ++v) {
            const bool inXml = present.count({ static_cast<int>(staff), static_cast<int>(v) }) > 0;
            // Voice 1 (index 0) always holds notes or rests, so never clear it here.
            if (v > 0 && !inXml) {
                offsets[v] = Fraction(0, 1);
                anyToClear = true;
            } else {
                offsets[v] = Fraction(1, 0); // invalid = skip this voice
            }
        }
        if (anyToClear) {
            score->makeGap1(tickFrom, staff, len, offsets);
        }
    }

    // 3. The paste copies each pasted note into the parts, but a tied note's tie arrives there as a
    //    separate tie, not linked to the full score's one (Note's copy constructor links partial ties
    //    only), and is wired up outside the undo stack. Undo, or a later edit of that tie, then
    //    changed the full score and left the part behind. Link them like a tie added by hand.
    linkPartTies(score, range);
    // 4. A pasted slur is attached to the chord or rest it was read with; when the paste rebuilt that
    //    one, the parts' copies of the slur kept pointing at something no longer in their score (the
    //    full score finds its ends again by position, the parts didn't: a slur with no start was saved).
    reanchorSlurs(score, range);
    return true;
}

//! Point every slur in `range` - in the full score and in each part - at the chord or rest at its ends.
void reanchorSlurs(Score* score, const MeasureRange& range)
{
    for (const auto& i : score->spannerMap().findOverlapping(range.tickFrom, range.tickTo - 1)) {
        Spanner* main = i.value;
        if (!main->isSlur() || main->staffIdx() < range.staffFrom || main->staffIdx() >= range.staffTo) {
            continue;
        }
        std::list<EngravingObject*> copies = main->linkList();
        if (copies.empty()) {
            copies.push_back(main);
        }
        for (EngravingObject* o : copies) {
            if (!o->isSlur()) {
                continue;
            }
            Spanner* sp = toSpanner(o);
            Score* sc = sp->score();
            // Keep an end that is a grace note of this score (found by position it would be the main chord).
            auto keep = [sc](const EngravingItem* e) {
                return e && e->score() == sc && e->isChord() && toChord(e)->isGrace();
            };
            if (!keep(sp->startElement())) {
                if (ChordRest* cr = sc->findCR(sp->tick(), sp->track()); cr && cr != sp->startElement()) {
                    sp->setStartElement(cr);
                }
            }
            if (!keep(sp->endElement())) {
                if (ChordRest* cr = sc->findCR(sp->tick2(), sp->effectiveTrack2()); cr && cr != sp->endElement()) {
                    sp->setEndElement(cr);
                }
            }
        }
    }
}

//! The lines (slurs, 8va, hairpins...) on one staff of a score that overlap [from, to): start, end, type,
//! and whether a slur's ends are in that score at all.
static std::vector<QString> staffLines(Score* sc, staff_idx_t staff, int from, int to)
{
    std::vector<QString> out;
    for (const auto& i : sc->spannerMap().findOverlapping(from, to - 1)) {
        const Spanner* sp = i.value;
        if (sp->isTie() || sp->systemFlag() || sp->staffIdx() != staff) {
            continue;
        }
        QString sig = QString("%1:%2-%3").arg(sp->typeName()).arg(sp->tick().ticks()).arg(sp->tick2().ticks());
        if (sp->isSlur()) {
            const bool endsHere = sp->startElement() && sp->startElement()->score() == sc
                                  && sp->endElement() && sp->endElement()->score() == sc;
            sig += endsHere ? "" : " (ends not in this score)";
        }
        out.push_back(sig);
    }
    std::sort(out.begin(), out.end());
    return out;
}

//! For every tie starting in `range`, link its copy in each part to it (see applyMeasures, step 3).
static void linkPartTies(Score* score, const MeasureRange& range)
{
    const Fraction to = Fraction::fromTicks(range.tickTo);
    Measure* m = score->tick2measure(Fraction::fromTicks(range.tickFrom));
    for (Segment* s = m ? m->first(SegmentType::ChordRest) : nullptr; s && s->tick() < to; s = s->next1(SegmentType::ChordRest)) {
        for (track_idx_t t = range.staffFrom * VOICES; t < range.staffTo * VOICES; ++t) {
            EngravingItem* e = s->element(t);
            if (!e || !e->isChord()) {
                continue;
            }
            for (Note* n : toChord(e)->notes()) {
                Tie* mainTie = n->tieFor();
                if (!mainTie) {
                    continue;
                }
                for (EngravingObject* o : n->linkList()) {
                    if (o == n || !o->isNote() || toNote(o)->score() == score) {
                        continue;
                    }
                    Tie* partTie = toNote(o)->tieFor();
                    if (partTie && partTie != mainTie && !partTie->links()) {
                        score->undo(new Link(partTie, mainTie));
                    }
                }
            }
        }
    }
}

//! What a track holds from `from` to `to`, one entry per chord/rest: tick, kind, length, pitches, ties.
static std::vector<std::pair<int, QString> > trackContent(Score* sc, track_idx_t track, const Fraction& from, const Fraction& to)
{
    std::vector<std::pair<int, QString> > out;
    Measure* m = sc->tick2measure(from);
    for (Segment* s = m ? m->first(SegmentType::ChordRest) : nullptr; s && s->tick() < to; s = s->next1(SegmentType::ChordRest)) {
        if (s->tick() < from) {
            continue;
        }
        const EngravingItem* e = s->element(track);
        if (!e || !e->isChordRest()) {
            continue;
        }
        const ChordRest* cr = toChordRest(e);
        QString sig = QString("%1%2").arg(cr->isChord() ? "C" : (cr->isRest() ? "R" : "M")).arg(cr->actualTicks().ticks());
        if (cr->isChord()) {
            QStringList notes;
            for (const Note* n : toChord(cr)->notes()) {
                notes << QString("%1%2%3").arg(n->pitch()).arg(n->tieFor() ? "~" : "").arg(n->tieBack() ? "<" : "");
            }
            notes.sort();
            sig += ":" + notes.join(',');
        }
        out.emplace_back(s->tick().ticks(), sig);
    }
    return out;
}

bool partsMatchScore(Score* score, const MeasureRange& range, QString* why)
{
    const Fraction from = Fraction::fromTicks(range.tickFrom);
    const Fraction to = Fraction::fromTicks(range.tickTo);
    for (staff_idx_t si = range.staffFrom; si < range.staffTo && si < score->nstaves(); ++si) {
        Staff* main = score->staff(si);
        for (Staff* linked : main->staffList()) {
            if (linked == main || linked->score() == score) {
                continue; // only the parts (a linked staff in the full score itself, e.g. tablature, may differ)
            }
            if (staffLines(score, si, range.tickFrom, range.tickTo) != staffLines(linked->score(), linked->idx(), range.tickFrom, range.tickTo)) {
                if (why) {
                    *why = QString("part \"%1\" has different slurs or lines from the score on staff %2 (ticks %3-%4)")
                           .arg(linked->score()->name().toQString()).arg(si + 1).arg(range.tickFrom).arg(range.tickTo);
                }
                return false;
            }
            for (voice_idx_t v = 0; v < VOICES; ++v) {
                const track_idx_t t = si * VOICES + v;
                const track_idx_t lt = main->getLinkedTrackInStaff(linked, t);
                if (lt == muse::nidx) {
                    continue; // this voice isn't in that part
                }
                if (trackContent(score, t, from, to) != trackContent(linked->score(), lt, from, to)) {
                    if (why) {
                        *why = QString("part \"%1\" differs from the score on staff %2, voice %3 (ticks %4-%5)")
                               .arg(linked->score()->name().toQString()).arg(si + 1).arg(v + 1)
                               .arg(range.tickFrom).arg(range.tickTo);
                    }
                    return false;
                }
            }
        }
    }
    return true;
}
}

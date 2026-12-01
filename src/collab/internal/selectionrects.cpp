/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Collab fork — share what each person has selected.
 */
#include "selectionrects.h"
#include "scoreanchor.h"

#include <cmath>
#include <map>

#include <QJsonArray>

#include "engraving/dom/engravingitem.h"
#include "engraving/dom/page.h"
#include "engraving/dom/score.h"
#include "engraving/dom/select.h"
#include "engraving/dom/system.h"

using namespace mu::engraving;

namespace mu::collab {
static constexpr size_t MAX_OUTLINES = 300; // keep huge list selections cheap to send

static void addOutline(QJsonArray& out, const Score* score, const Page* page, const RectF& canvasRect)
{
    if (!page || canvasRect.isEmpty()) {
        return;
    }
    const RectF r = canvasRect.translated(-page->pos());
    out.append(QJsonArray { static_cast<int>(score->pageIdx(page)), r.x(), r.y(), r.width(), r.height() });
}

//! An item's box anchored to the music: top-left corner as an anchor, then width and height.
static void addBox(QJsonArray& out, const Score* score, const EngravingItem* e, const RectF& canvasRect)
{
    if (canvasRect.isEmpty()) {
        return;
    }
    const EngravingItem* sys = e->findAncestor(ElementType::SYSTEM);
    const ScoreAnchor a = anchorAt(score, canvasRect.topLeft(), sys ? toSystem(sys) : nullptr);
    if (!a.valid()) {
        return;
    }
    QJsonArray box;
    appendAnchor(box, a);
    box.append(std::round(canvasRect.width() * 10) / 10);
    box.append(std::round(canvasRect.height() * 10) / 10);
    out.append(box);
}

QJsonObject selectionFields(const Score* score)
{
    QJsonArray outlines;
    if (!score) {
        return QJsonObject { { "outlines", outlines } };
    }
    const Selection& sel = score->selection();
    if (sel.isNone()) {
        return QJsonObject { { "outlines", outlines }, { "boxes", QJsonArray() } };
    }

    if (sel.isRange()) {
        // One box per system: union of everything selected on that line.
        std::map<const System*, RectF> perSystem;
        for (const EngravingItem* e : sel.elements()) {
            const EngravingItem* sys = e->findAncestor(ElementType::SYSTEM);
            if (!sys) {
                continue;
            }
            RectF& r = perSystem[toSystem(sys)];
            const RectF er = e->canvasBoundingRect();
            r = r.isEmpty() ? er : r.united(er);
        }
        for (const auto& pair : perSystem) {
            addOutline(outlines, score, pair.first->page(), pair.second);
        }
        const QJsonArray range { sel.tickStart().ticks(), sel.tickEnd().ticks(),
                                 static_cast<int>(sel.staffStart()), static_cast<int>(sel.staffEnd()) };
        return QJsonObject { { "outlines", outlines }, { "range", range } };
    }

    QJsonArray boxes;
    for (const EngravingItem* e : sel.elements()) {
        if (static_cast<size_t>(outlines.size()) >= MAX_OUTLINES) {
            break;
        }
        const EngravingItem* page = e->findAncestor(ElementType::PAGE);
        const RectF r = e->canvasBoundingRect();
        addOutline(outlines, score, page ? toPage(page) : nullptr, r);
        addBox(boxes, score, e, r);
    }
    return QJsonObject { { "outlines", outlines }, { "boxes", boxes } };
}
}

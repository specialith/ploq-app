/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Collab fork — live cursors (Phase 4).
 *
 * Cursors travel as a spot on the music — a chord/rest column and a staff plus
 * an offset, in score units (scoreanchor.h) — never screen pixels, so they line
 * up whatever each person's zoom, scroll or view mode (page / continuous). Each
 * side finds that spot in its own layout, then converts through its own
 * zoom/scroll when drawing. Messages also carry page number + position on that
 * page for apps from before anchors (right only in the same view mode).
 *
 * Performance: a cursor move repaints only the small strips where that
 * cursor was and now is (QQuickPaintedItem::update(rect)), never the whole
 * score — a full-score repaint per mouse move is what made v1 feel slow.
 */
#pragma once

#include <deque>
#include <functional>
#include <map>
#include <set>
#include <vector>

#include <QJsonArray>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QRectF>
#include <QString>
#include <QTimer>

#include "draw/types/geometry.h"
#include "draw/types/transform.h"
#include "global/types/color.h"

#include "scoreanchor.h"

namespace mu::engraving {
class Score;
}

namespace muse::draw {
class Painter;
}

namespace mu::collab {
class CursorLayer
{
public:
    using SendFn = std::function<void (const QJsonObject&)>;

    CursorLayer();

    void setSend(SendFn send);
    void setScore(engraving::Score* score);
    void setLocalColor(const QString& color);

    // Local mouse (from the canvas hooks).
    void localMoved(const muse::PointF& logicalPos);
    void localLeft();

    //! `wanted` if it's a valid, non-blue colour; otherwise a non-blue
    //! palette colour picked by `seed`. Blue is MuseScore's own selection colour.
    static QString safeColor(const QString& wanted, qint64 seed);

    // Local selection (fields from selectionFields()); sent only if changed.
    void sendSelection(const QJsonObject& fields);
    void resendSelection(); // e.g. after reconnecting


    // From the server.
    void onRemoteSelection(const QJsonObject& msg);
    void onRemoteCursor(const QJsonObject& msg);
    void onPresence(const QJsonArray& peers);
    void clear();

    void paint(muse::draw::Painter* painter, QQuickPaintedItem* view);

private:
    struct Waypoint {
        ScoreAnchor spot;
        double at = 0.0; // when to move there, ms on m_clock
    };

    struct Remote {
        QString name;
        muse::Color color;
        ScoreAnchor spot;     // latest spot received (found again in our layout when our view mode changes)
        int page = -1;
        muse::PointF pos;     // `spot` in our layout: relative to the page's top-left, score units
        int drawnPage = -1;
        muse::PointF drawnPos; // where it's drawn now: glides toward `pos` each frame
        double opacity = 0.0;  // fades to 0 after IDLE_FADE_AFTER_MS without movement
        qint64 lastMoveMs = 0;
        bool hidden = true;
        QRectF drawnRect;     // where it was last painted, canvas item coords
        double tagWidth = 160; // name tag size in item coords (measured at paint)
        double tagHeight = 22;
        // Their selection, as sent: a range, anchored boxes, or (apps from before anchors) page outlines.
        // Drawn through our current layout each paint, so it follows our view mode and edits.
        bool anchoredSelection = false; // a range or boxes came: the outlines are only for older apps
        bool hasRange = false;
        int range[4] = { 0, 0, 0, 0 }; // startTick, endTick, staffStart, staffEnd
        std::vector<std::pair<ScoreAnchor, muse::SizeF> > boxes;
        std::vector<std::pair<int, muse::RectF> > selection; // page index, box relative to page
        std::deque<Waypoint> queue; // their recorded path, replayed with its original timing
        double queueEnd = 0.0;      // when the last queued point plays
        bool hideAfterQueue = false; // they left the score: hide once the replay ends
    };

    void sendNow(const QJsonObject& msg);
    void addSample(const muse::PointF& rel, const muse::PointF& canvasPos, double t);
    void flushBatch(); // send the recorded path now
    void dropBatch();  // forget it (nobody to send it to)
    //! Play the queued path points that are due; hide if it was their last.
    void playDue(Remote& r, double now);
    //! Point `r` at a new spot: glides there, or snaps if it's far / another page.
    void moveRemoteTo(Remote& r, const ScoreAnchor& spot);
    //! Our view mode changed: find everyone's cursor again in the new layout.
    void relocateRemotes();
    //! `r`'s selection boxes in our current layout: page index, box relative to the page.
    std::vector<std::pair<int, muse::RectF> > selectionBoxes(const Remote& r) const;
    void updateIdentity(int id, Remote& r, const QJsonObject& msg);

    //! Where `r` would be drawn now, in canvas item coordinates (empty if unknown).
    QRectF rectFor(const Remote& r) const;
    //! Distance between two spots on the same page, in screen pixels.
    double screenDistance(const muse::PointF& a, const muse::PointF& b) const;
    void startAnimation();
    int frameIntervalMs() const; // ~1000 / screen refresh rate, 120..360 fps
    void animationFrame(); // glide + fade, once per screen refresh (>= 120/s) while anything is visible
    void markDirty(const QRectF& rect);
    void markAllDirty();
    void flushRepaint();

    SendFn m_send;
    engraving::Score* m_score = nullptr;
    QString m_localColor;

    // Our cursor, sent in batches (see CURSOR_BATCH_MS) and only when someone else is here.
    bool m_othersPresent = false;
    QTimer m_batchTimer;
    QJsonArray m_batchPath; // x, y, ms since m_batchStartT, repeated
    int m_batchPage = -1;
    double m_batchStartT = 0.0;
    double m_lastSampleT = 0.0;
    QJsonArray m_batchAnchors; // the same points as anchors: tick, staff, dx, dy, repeated
    muse::PointF m_unsampledPos; // latest move too soon after the last point
    muse::PointF m_unsampledCanvasPos;
    double m_unsampledT = 0.0;
    bool m_hasUnsampled = false;
    int m_lastSentPage = -1;
    muse::PointF m_lastSentPos;
    bool m_shownToOthers = false; // sent a position since the last "hidden"

    QTimer m_animation;
    QElapsedTimer m_clock;
    double m_lastFrameT = 0.0; // ms on m_clock

    QString m_fpsLogPath; // COLLAB_FPS_LOG: append paints/s here (measuring only)
    int m_fpsPaints = 0;
    qint64 m_fpsWindowStart = 0;

    std::map<int, Remote> m_remotes; // by server client id
    QJsonObject m_lastSentSelection;
    int m_layoutMode = -1; // our view mode at the last paint (engraving::LayoutMode)

    // From the last paint: score units → painter coords, and the canvas's
    // device pixel ratio (painter coords = item coords × dpr).
    muse::draw::Transform m_lastToPainter;
    double m_lastDpr = 1.0;
    bool m_haveTransform = false;

    QTimer m_repaint;
    QRectF m_dirty;
    bool m_fullRepaint = false;
    std::vector<QPointer<QQuickPaintedItem> > m_views;
};
}

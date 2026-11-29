#include "SnowEngine.h"

#include <QCoreApplication>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {

void testWindowSyncAndOcclusion() {
    SnowEngine engine;
    engine.setVirtualBounds(QRectF(0, 0, 1920, 1080), {QRectF(0, 0, 1920, 1080)});

    const QString json = QStringLiteral(R"([
        {"id":"w1","x":100,"y":200,"w":600,"h":400,"z":1,"visible":true,"minimized":false,"fullScreen":false,"dock":false},
        {"id":"w2","x":250,"y":150,"w":400,"h":300,"z":5,"visible":true,"minimized":false,"fullScreen":false,"dock":false},
        {"id":"d1","x":0,"y":1032,"w":1920,"h":48,"z":10,"visible":true,"minimized":false,"fullScreen":false,"dock":true}
    ])");
    engine.syncWindowsFromJson(json);

    const auto visible = engine.sortedVisibleWindows();
    assert(visible.size() == 2); // docks are stored separately in m_docks
    assert(visible[0]->id == QStringLiteral("w1"));
    assert(visible[1]->id == QStringLiteral("w2"));

    // w2 (z=5) overlaps w1 (z=1), so visibleClipForWindow(w1) must exclude w2's rect
    const QRegion clip = engine.visibleClipForWindow(visible[0], QRect(0, 0, 1920, 1080));
    assert(!clip.contains(QPoint(300, 200)));
    assert(clip.contains(QPoint(120, 220)));

    engine.removeWindowById(QStringLiteral("w2"));
    assert(engine.sortedVisibleWindows().size() == 1);
}

void testParameterClampingAndIdleMotion() {
    SnowEngine engine;
    engine.setFlakeCount(60000);
    assert(engine.flakeCount() == 50000);
    engine.setFlakeCount(-10);
    assert(engine.flakeCount() == 0);

    engine.setFallAngleDeg(120.0);
    assert(std::abs(engine.fallAngleDeg() - 60.0) < 1e-6);
    engine.setSpeedMultiplier(10.0);
    assert(std::abs(engine.speedMultiplier() - 3.0) < 1e-6);
    engine.setMotionBlur(5.0);
    assert(std::abs(engine.motionBlur() - 1.0) < 1e-6);

    // Pause with 0 flakes -> hasActiveMotion() becomes false once settled
    engine.setEnabled(false);
    engine.clearAllSnow(false);
    for (int i = 0; i < 10; ++i) {
        engine.step(0.016);
    }
    assert(!engine.hasActiveMotion());

    // Enabling snow immediately marks active motion
    engine.setFlakeCount(120);
    engine.setEnabled(true);
    assert(engine.hasActiveMotion());
    engine.step(0.016);
    assert(static_cast<int>(engine.snowflakes().size()) == 120);
}

void testSnowmanBuildDragAndClear() {
    SnowEngine engine;
    engine.setVirtualBounds(QRectF(0, 0, 1920, 1080), {QRectF(0, 0, 1920, 1080)});
    engine.syncWindowsFromJson(QStringLiteral(R"([
        {"id":"w1","x":200,"y":500,"w":500,"h":300,"z":1,"visible":true,"minimized":false,"fullScreen":false,"dock":false}
    ])"));

    engine.beginSnowmanBuild();
    assert(engine.isBuildingSnowman());

    // Roll 3 snowballs above w1
    for (int stage = 0; stage < 3; ++stage) {
        engine.beginRollBall(400.0, 480.0 - stage * 35.0);
        engine.moveRollBall(440.0, 480.0 - stage * 35.0);
        engine.moveRollBall(410.0, 480.0 - stage * 35.0);
        const bool finished = engine.endRollBall(410.0, 480.0 - stage * 35.0);
        assert(finished == (stage == 2));
    }

    assert(!engine.isBuildingSnowman());
    assert(engine.snowmen().size() == 1);
    assert(engine.snowmen()[0].stage == 3);

    // Let snowman settle
    for (int i = 0; i < 40; ++i) {
        engine.step(0.016);
    }

    // Hit test & drag
    const Snowman &sm = engine.snowmen()[0];
    const QString hitId = engine.hitTestSnowman(sm.x, sm.y - 10.0);
    assert(hitId == sm.id);
    assert(engine.beginDragSnowman(sm.x, sm.y - 10.0));
    assert(engine.isDraggingSnowman());
    engine.moveDragSnowman(550.0, 495.0);
    engine.endDragSnowman(550.0, 495.0);
    assert(!engine.isDraggingSnowman());

    engine.clearSnowmen(true);
    assert(engine.snowmen().empty());
    assert(!engine.particles().empty());
}

void testWobblyWindowsLagAndSettle() {
    SnowEngine engine;
    engine.setVirtualBounds(QRectF(0, 0, 1920, 1080), {QRectF(0, 0, 1920, 1080)});
    engine.setWobblyWindowsEnabled(true);
    assert(engine.wobblyWindowsEnabled());

    engine.syncWindowsFromJson(QStringLiteral(R"([
        {"id":"w1","x":300,"y":300,"w":500,"h":300,"z":1,"visible":true,"minimized":false,"fullScreen":false,"dock":false,"moving":false,"resizing":false}
    ])"));

    // Move window down by 20px while dragging: visualOffsetY should lag negative (above new frameY)
    engine.updateWindowFromJson(QStringLiteral(
        R"({"id":"w1","x":300,"y":320,"w":500,"h":300,"z":1,"visible":true,"minimized":false,"fullScreen":false,"dock":false,"moving":true,"resizing":false})"
    ));

    const TrackedWindow *win = engine.findWindowById(QStringLiteral("w1"));
    assert(win != nullptr);
    assert(win->visualOffsetY < -1.0);
    assert(win->wobbleTimer > 0.0);
    assert(win->liftY >= -4.5);

    // Release and step forward ~1 second: damped spring should settle back to 0
    engine.updateWindowFromJson(QStringLiteral(
        R"({"id":"w1","x":300,"y":320,"w":500,"h":300,"z":1,"visible":true,"minimized":false,"fullScreen":false,"dock":false,"moving":false,"resizing":false})"
    ));
    for (int i = 0; i < 65; ++i) {
        engine.step(0.016);
    }
    win = engine.findWindowById(QStringLiteral("w1"));
    assert(win != nullptr);
    assert(std::abs(win->visualOffsetY) < 0.25);
    assert(win->wobbleTimer == 0.0);
}

void testUpwardMovingWindowCatchesSnow() {
    SnowEngine engine;
    engine.setVirtualBounds(QRectF(0, 0, 1920, 1080), {QRectF(0, 0, 1920, 1080)});
    engine.setFlakeCount(1500);
    engine.setEnabled(true);

    engine.syncWindowsFromJson(QStringLiteral(R"([
        {"id":"w1","x":200,"y":600,"w":1200,"h":300,"z":1,"visible":true,"minimized":false,"fullScreen":false,"dock":false,"moving":false,"resizing":false}
    ])"));

    // Let flakes populate the sky above the window
    for (int i = 0; i < 20; ++i) {
        engine.step(0.016);
    }
    const double snowBefore = engine.findWindowById(QStringLiteral("w1"))->totalSnow();

    // Sweep window upward by 8px: flakes in the swept band should land rather than tunnel through
    engine.updateWindowFromJson(QStringLiteral(
        R"({"id":"w1","x":200,"y":592,"w":1200,"h":300,"z":1,"visible":true,"minimized":false,"fullScreen":false,"dock":false,"moving":true,"resizing":false})"
    ));
    engine.step(0.016);

    const double snowAfter = engine.findWindowById(QStringLiteral("w1"))->totalSnow();
    assert(snowAfter >= snowBefore);
}

} // namespace

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);

    testWindowSyncAndOcclusion();
    testParameterClampingAndIdleMotion();
    testSnowmanBuildDragAndClear();
    testWobblyWindowsLagAndSettle();
    testUpwardMovingWindowCatchesSnow();

    std::printf("All SnowEngine tests passed!\n");
    return 0;
}

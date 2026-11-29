#pragma once

#include "SnowTypes.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QRectF>
#include <QRegion>
#include <QString>
#include <random>
#include <vector>

class SnowEngine : public QObject {
    Q_OBJECT
public:
    explicit SnowEngine(QObject *parent = nullptr);

    void setVirtualBounds(const QRectF &bounds, const std::vector<QRectF> &screenRects);

    void syncWindowsFromJson(const QString &json);
    void updateWindowFromJson(const QString &json);
    void removeWindowById(const QString &id);

    void step(double dt);

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    void setAccumulateOnWindows(bool accumulate);
    bool accumulateOnWindows() const { return m_accumulateOnWindows; }

    void setBottomDriftEnabled(bool enabled);
    bool bottomDriftEnabled() const { return m_bottomDriftEnabled; }

    void setIntensity(SnowIntensity intensity);
    SnowIntensity intensity() const { return m_intensity; }

    void setFlakeCount(int count);
    int flakeCount() const { return m_flakeCount; }

    void setFallAngleDeg(double angleDeg);
    double fallAngleDeg() const { return m_fallAngleDeg; }

    void setSpeedMultiplier(double multiplier);
    double speedMultiplier() const { return m_speedMultiplier; }

    void setMotionBlur(double blur);
    double motionBlur() const { return m_motionBlur; }

    void setWobblyWindowsEnabled(bool enabled);
    bool wobblyWindowsEnabled() const { return m_wobblyWindowsEnabled; }

    void clearAllSnow(bool dropAsParticles = true);

    // Interactive snowman building & simulation
    void beginSnowmanBuild();
    void cancelSnowmanBuild();
    void beginRollBall(double worldX, double worldY);
    void moveRollBall(double worldX, double worldY);
    bool endRollBall(double worldX, double worldY); // returns true if snowman finished
    void clearSnowmen(bool shatter = true);
    bool isBuildingSnowman() const { return m_roll.active; }
    const SnowballRollPreview &rollPreview() const { return m_roll; }
    const std::vector<Snowman> &snowmen() const { return m_snowmen; }

    QString hitTestSnowman(double worldX, double worldY) const;
    bool beginDragSnowman(double worldX, double worldY);
    void moveDragSnowman(double worldX, double worldY);
    void endDragSnowman(double worldX, double worldY);
    bool isDraggingSnowman() const { return !m_dragSnowmanId.isEmpty(); }
    const TrackedWindow *findWindowById(const QString &id) const;

    const std::vector<Snowflake> &snowflakes() const { return m_flakes; }
    const std::vector<DislodgedParticle> &particles() const { return m_particles; }
    std::vector<const TrackedWindow *> sortedVisibleWindows() const;
    QRegion visibleClipForWindow(const TrackedWindow *target, const QRect &screenRect) const;

    const std::vector<double> &bottomDrift() const { return m_bottomDrift; }
    QRectF virtualBounds() const { return m_bounds; }
    double simTime() const { return m_simTime; }
    bool hasActiveMotion() const;

Q_SIGNALS:
    void stateChanged();
    void snowmanBuildFinished();

private:
    void applyWindowData(TrackedWindow &win, double nx, double ny, double nw, double nh,
                         int z, bool visible, bool minimized, bool fullScreen,
                         bool moving = false, bool resizing = false);
    void detectShake(TrackedWindow &win, double nx, double ny, qint64 nowMs);
    void fractureAndShed(TrackedWindow &win, int numChunks, double intensity, double impulseVx, double impulseVy);
    void emitPowderBurst(const TrackedWindow &win, double worldX, double worldY, int count, double baseVx, double baseVy);
    void shedAllSnowFromWindow(TrackedWindow &win, double impulseVx, double impulseVy);
    void advectSnowpack(TrackedWindow &win, double dt);
    void depositSnowOnWindow(TrackedWindow &win, double worldX, double amount);
    void relaxSnowdrift(TrackedWindow &win, double dt);
    void relaxBottomDrift();
    bool isOccludedAt(double worldX, double worldY, int targetZ) const;
    void spawnFlake(bool randomY);
    void updateSnowmen(double dt);
    void shatterSnowman(const Snowman &sm, double impulseVx, double impulseVy);
    void findLandingSurface(double worldX, double startY, QString &outHostId, double &outY) const;
    double floorYAt(double worldX) const;
    double scoopSnowNear(double worldX, double worldY, double radius);
    double randRange(double lo, double hi);
    int randInt(int lo, int hi);

    QRectF m_bounds{0, 0, 1920, 1080};
    std::vector<QRectF> m_screenRects;

    QHash<QString, TrackedWindow> m_windows;
    QHash<QString, QRectF> m_docks;
    std::vector<Snowflake> m_flakes;
    std::vector<DislodgedParticle> m_particles;
    std::vector<double> m_bottomDrift;
    std::vector<Snowman> m_snowmen;
    SnowballRollPreview m_roll;
    int m_nextSnowmanSeq = 1;
    QString m_dragSnowmanId;
    double m_dragOffsetX = 0.0;
    double m_dragOffsetY = 0.0;
    double m_dragPrevX = 0.0;

    QElapsedTimer m_clock;
    double m_simTime = 0.0;
    double m_wind = 8.0;

    bool m_enabled = true;
    bool m_accumulateOnWindows = true;
    bool m_bottomDriftEnabled = false;
    SnowIntensity m_intensity = SnowIntensity::Medium;
    int m_flakeCount = 300;
    double m_fallAngleDeg = 0.0;
    double m_speedMultiplier = 1.0;
    double m_motionBlur = 0.25;
    bool m_wobblyWindowsEnabled = false;

    std::mt19937 m_rng;
};

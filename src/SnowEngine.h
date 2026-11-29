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

    void clearAllSnow(bool dropAsParticles = true);

    const std::vector<Snowflake> &snowflakes() const { return m_flakes; }
    const std::vector<DislodgedParticle> &particles() const { return m_particles; }
    std::vector<const TrackedWindow *> sortedVisibleWindows() const;
    QRegion visibleClipForWindow(const TrackedWindow *target, const QRect &screenRect) const;

    const std::vector<double> &bottomDrift() const { return m_bottomDrift; }
    QRectF virtualBounds() const { return m_bounds; }

Q_SIGNALS:
    void stateChanged();

private:
    void applyWindowData(TrackedWindow &win, double nx, double ny, double nw, double nh,
                         int z, bool visible, bool minimized, bool fullScreen);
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
    double randRange(double lo, double hi);
    int randInt(int lo, int hi);

    QRectF m_bounds{0, 0, 1920, 1080};
    std::vector<QRectF> m_screenRects;

    QHash<QString, TrackedWindow> m_windows;
    std::vector<Snowflake> m_flakes;
    std::vector<DislodgedParticle> m_particles;
    std::vector<double> m_bottomDrift;

    QElapsedTimer m_clock;
    double m_simTime = 0.0;
    double m_wind = 8.0;

    bool m_enabled = true;
    bool m_accumulateOnWindows = true;
    bool m_bottomDriftEnabled = false;
    SnowIntensity m_intensity = SnowIntensity::Medium;

    std::mt19937 m_rng;
};

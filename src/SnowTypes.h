#pragma once

#include <QElapsedTimer>
#include <QRectF>
#include <QString>
#include <vector>

struct TrackedWindow {
    QString id;
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
    int z = 0;
    bool visible = false;
    bool minimized = false;
    bool fullScreen = false;

    // Snow accumulation heightfield across top edge (each bucket is kBucketWidth px wide)
    static constexpr double kBucketWidth = 4.0;
    static constexpr double kMaxSnowHeight = 26.0;
    std::vector<double> snowHeights;

    // Visual & physical inertia state of the snowpack on top of the window
    double shearOffset = 0.0;
    double sloshVel = 0.0;     // horizontal sliding velocity of snow relative to window (px/s)
    double advectAccum = 0.0;  // sub-bucket advection accumulator
    double liftY = 0.0;        // vertical offset (negative = lifted above titlebar)
    double liftVy = 0.0;

    // Velocity & shake detection state
    bool hasPrevPos = false;
    double prevX = 0.0;
    double prevY = 0.0;
    qint64 lastMoveMs = 0;
    double instVx = 0.0;
    double instVy = 0.0;
    double smoothVx = 0.0;
    double smoothVy = 0.0;

    int dirX = 0;
    double anchorX = 0.0;
    double extremeX = 0.0;
    qint64 swingStartMsX = 0;

    int dirY = 0;
    double anchorY = 0.0;
    double extremeY = 0.0;
    qint64 swingStartMsY = 0.0;

    double shakeEnergy = 0.0;
    double ignoreDropTimer = 0.0;

    QRectF rect() const {
        return QRectF(x, y, w, h);
    }

    double maxSnow() const {
        double m = 0.0;
        for (double v : snowHeights) {
            if (v > m) m = v;
        }
        return m;
    }

    double totalSnow() const {
        double s = 0.0;
        for (double v : snowHeights) {
            s += v;
        }
        return s;
    }

    void resizeBuckets(double newWidth);
};

struct Snowflake {
    double x = 0.0;
    double y = 0.0;
    double prevY = 0.0;
    double radius = 2.5;
    double fallSpeed = 60.0;
    double swayAmp = 18.0;
    double swayFreq = 1.6;
    double swayPhase = 0.0;
    double alpha = 0.85;
    int spriteIndex = 0; // 0: tiny dot, 1: soft small, 2: soft medium, 3: crystal large
};

enum class ParticleKind {
    Powder = 0, // Fine misty snow puff with high air drag
    Flake = 1,  // Medium snow flake
    Clump = 2   // Cohesive irregular snow chunk with rotation & splash
};

struct DislodgedParticle {
    double x = 0.0;
    double y = 0.0;
    double prevY = 0.0;
    double vx = 0.0;
    double vy = 0.0;
    double radius = 3.0;
    double alpha = 0.95;
    double life = 0.0;
    double maxLife = 6.0;
    double rotation = 0.0;
    double rotSpeed = 0.0;
    double drag = 1.6;
    double gravityScale = 1.0;
    int shapeSeed = 0;
    ParticleKind kind = ParticleKind::Flake;
    QString ignoreWindowId;
    double ignoreTimer = 0.0;
};

enum class SnowIntensity {
    Light = 0,
    Medium = 1,
    Blizzard = 2
};

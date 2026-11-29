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
    bool moving = false;
    bool resizing = false;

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
    double visualOffsetX = 0.0; // damped spring offset to follow KWin Wobbly Windows lag
    double visualOffsetY = 0.0;
    double visualVelX = 0.0;
    double visualVelY = 0.0;
    double wobbleTimer = 0.0;   // active while wobbly window is moving/resizing/settling

    // Velocity & shake detection state
    bool hasPrevPos = false;
    double prevX = 0.0;
    double prevY = 0.0;
    double prevFrameY = 0.0;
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
    double vx = 0.0;
    double vy = 0.0;
    double radius = 2.5;
    double fallSpeed = 60.0;
    double swayAmp = 18.0;
    double swayFreq = 1.6;
    double swayPhase = 0.0;
    double rotation = 0.0;
    double rotSpeed = 0.0;
    double shimmerPhase = 0.0;
    double alpha = 0.85;
    int spriteIndex = 0; // 0: far mist, 1: mid crisp, 2: soft puff, 3: bokeh, 4..7: crystal variants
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

struct Snowman {
    QString id;
    QString hostWindowId; // Empty if standing on screen floor
    double relX = 0.0;    // X offset relative to host window (or world X on floor)
    double x = 0.0;       // Current world X (center)
    double y = 0.0;       // Current world Y (bottom contact point)
    double vy = 0.0;
    bool grounded = true;

    int stage = 0;        // 1: base placed, 2: base+mid placed, 3: complete!
    double rBase = 26.0;
    double rMid = 19.0;
    double rHead = 13.0;

    int scarfColorIndex = 0;
    int hatStyle = 0;

    double tiltAngle = 0.0; // Radians, wobbles when host window shakes
    double tiltVel = 0.0;
    double damage = 0.0;
    double swayPhase = 0.0;
    bool beingDragged = false;

    QRectF boundingRect() const {
        const double halfW = std::max(rBase * 1.25, rMid * 1.9);
        const double topPad = rHead * 1.1;
        return QRectF(x - halfW, y - totalHeight() - topPad, halfW * 2.0, totalHeight() + topPad + 6.0);
    }

    double totalHeight() const {
        double h = rBase * 2.0;
        if (stage >= 2) h += rMid * 1.65;
        if (stage >= 3) h += rHead * 1.65;
        return h;
    }
};

struct SnowballRollPreview {
    bool active = false;
    bool dragging = false;
    int stage = 0; // 0: base, 1: mid, 2: head
    double x = 0.0;
    double y = 0.0;
    double radius = 16.0;
    double rollAngle = 0.0;
    QString targetSnowmanId;
};

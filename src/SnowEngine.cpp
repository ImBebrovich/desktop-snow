#include "SnowEngine.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {
constexpr double kMaxParticles = 1600;
constexpr double kShakeThreshold = 0.55;
constexpr double kGravity = 560.0;
} // namespace

void TrackedWindow::resizeBuckets(double newWidth) {
    const int targetCount = std::max(1, static_cast<int>(std::ceil(newWidth / kBucketWidth)));
    if (snowHeights.empty()) {
        snowHeights.assign(targetCount, 0.0);
        return;
    }
    if (static_cast<int>(snowHeights.size()) == targetCount) {
        return;
    }
    std::vector<double> next(targetCount, 0.0);
    const int oldCount = static_cast<int>(snowHeights.size());
    for (int i = 0; i < targetCount; ++i) {
        const double srcPos = (static_cast<double>(i) / std::max(1, targetCount - 1)) * std::max(0, oldCount - 1);
        const int i0 = static_cast<int>(std::floor(srcPos));
        const int i1 = std::min(oldCount - 1, i0 + 1);
        const double t = srcPos - i0;
        next[i] = snowHeights[i0] * (1.0 - t) + snowHeights[i1] * t;
    }
    snowHeights = std::move(next);
}

SnowEngine::SnowEngine(QObject *parent)
    : QObject(parent)
    , m_rng(std::random_device{}()) {
    m_clock.start();
    setVirtualBounds(QRectF(0, 0, 1920, 1080), {QRectF(0, 0, 1920, 1080)});
}

double SnowEngine::randRange(double lo, double hi) {
    if (hi <= lo) return lo;
    std::uniform_real_distribution<double> dist(lo, hi);
    return dist(m_rng);
}

int SnowEngine::randInt(int lo, int hi) {
    if (hi <= lo) return lo;
    std::uniform_int_distribution<int> dist(lo, hi);
    return dist(m_rng);
}

void SnowEngine::setVirtualBounds(const QRectF &bounds, const std::vector<QRectF> &screenRects) {
    m_bounds = bounds.isEmpty() ? QRectF(0, 0, 1920, 1080) : bounds;
    m_screenRects = screenRects;
    if (m_screenRects.empty()) {
        m_screenRects.push_back(m_bounds);
    }

    const int bottomBuckets = std::max(1, static_cast<int>(std::ceil(m_bounds.width() / TrackedWindow::kBucketWidth)));
    m_bottomDrift.resize(bottomBuckets, 0.0);

    int targetFlakes = 250;
    if (m_intensity == SnowIntensity::Light) targetFlakes = 120;
    else if (m_intensity == SnowIntensity::Blizzard) targetFlakes = 460;

    while (static_cast<int>(m_flakes.size()) < targetFlakes) {
        spawnFlake(true);
    }
}

void SnowEngine::setEnabled(bool enabled) {
    if (m_enabled == enabled) return;
    m_enabled = enabled;
    emit stateChanged();
}

void SnowEngine::setAccumulateOnWindows(bool accumulate) {
    if (m_accumulateOnWindows == accumulate) return;
    m_accumulateOnWindows = accumulate;
    if (!m_accumulateOnWindows) {
        clearAllSnow(true);
    }
    emit stateChanged();
}

void SnowEngine::setBottomDriftEnabled(bool enabled) {
    if (m_bottomDriftEnabled == enabled) return;
    m_bottomDriftEnabled = enabled;
    if (!m_bottomDriftEnabled) {
        std::fill(m_bottomDrift.begin(), m_bottomDrift.end(), 0.0);
    }
    emit stateChanged();
}

void SnowEngine::setIntensity(SnowIntensity intensity) {
    if (m_intensity == intensity) return;
    m_intensity = intensity;
    emit stateChanged();
}

void SnowEngine::clearAllSnow(bool dropAsParticles) {
    for (auto it = m_windows.begin(); it != m_windows.end(); ++it) {
        TrackedWindow &win = it.value();
        if (dropAsParticles && win.visible) {
            shedAllSnowFromWindow(win, 0.0, 0.0);
        } else {
            std::fill(win.snowHeights.begin(), win.snowHeights.end(), 0.0);
        }
        win.shakeEnergy = 0.0;
        win.shearOffset = 0.0;
        win.sloshVel = 0.0;
        win.liftY = 0.0;
        win.liftVy = 0.0;
    }
    std::fill(m_bottomDrift.begin(), m_bottomDrift.end(), 0.0);
}

void SnowEngine::spawnFlake(bool randomY) {
    Snowflake f;
    f.x = randRange(m_bounds.left() - 60.0, m_bounds.right() + 60.0);
    f.y = randomY ? randRange(m_bounds.top(), m_bounds.bottom()) : (m_bounds.top() - randRange(4.0, 40.0));
    f.prevY = f.y;

    const double depth = randRange(0.0, 1.0);
    if (depth < 0.42) {
        f.spriteIndex = 0;
        f.radius = randRange(1.3, 2.0);
        f.fallSpeed = randRange(42.0, 68.0);
        f.alpha = randRange(0.45, 0.72);
        f.swayAmp = randRange(8.0, 16.0);
    } else if (depth < 0.78) {
        f.spriteIndex = 1;
        f.radius = randRange(2.1, 3.2);
        f.fallSpeed = randRange(68.0, 102.0);
        f.alpha = randRange(0.68, 0.90);
        f.swayAmp = randRange(14.0, 26.0);
    } else if (depth < 0.93) {
        f.spriteIndex = 2;
        f.radius = randRange(3.2, 4.4);
        f.fallSpeed = randRange(95.0, 130.0);
        f.alpha = randRange(0.78, 0.96);
        f.swayAmp = randRange(18.0, 34.0);
    } else {
        f.spriteIndex = 3;
        f.radius = randRange(4.5, 6.0);
        f.fallSpeed = randRange(82.0, 118.0);
        f.alpha = randRange(0.75, 0.95);
        f.swayAmp = randRange(22.0, 38.0);
    }

    if (m_intensity == SnowIntensity::Blizzard) {
        f.fallSpeed *= 1.35;
    }

    f.swayFreq = randRange(0.9, 2.3);
    f.swayPhase = randRange(0.0, 6.28318);
    m_flakes.push_back(f);
}

void SnowEngine::syncWindowsFromJson(const QString &json) {
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isArray()) return;

    const QJsonArray arr = doc.array();
    QSet<QString> seen;
    seen.reserve(arr.size());

    for (const QJsonValue &val : arr) {
        if (!val.isObject()) continue;
        const QJsonObject obj = val.toObject();
        const QString id = obj.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) continue;
        seen.insert(id);

        TrackedWindow &win = m_windows[id];
        win.id = id;
        applyWindowData(
            win,
            obj.value(QStringLiteral("x")).toDouble(),
            obj.value(QStringLiteral("y")).toDouble(),
            obj.value(QStringLiteral("w")).toDouble(),
            obj.value(QStringLiteral("h")).toDouble(),
            obj.value(QStringLiteral("z")).toInt(),
            obj.value(QStringLiteral("visible")).toBool(),
            obj.value(QStringLiteral("minimized")).toBool(),
            obj.value(QStringLiteral("fullScreen")).toBool()
        );
    }

    for (auto it = m_windows.begin(); it != m_windows.end();) {
        if (!seen.contains(it.key())) {
            if (it.value().visible && it.value().maxSnow() > 0.35) {
                shedAllSnowFromWindow(it.value(), 0.0, 0.0);
            }
            it = m_windows.erase(it);
        } else {
            ++it;
        }
    }
}

void SnowEngine::updateWindowFromJson(const QString &json) {
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject()) return;

    const QJsonObject obj = doc.object();
    const QString id = obj.value(QStringLiteral("id")).toString();
    if (id.isEmpty()) return;

    TrackedWindow &win = m_windows[id];
    win.id = id;
    applyWindowData(
        win,
        obj.value(QStringLiteral("x")).toDouble(),
        obj.value(QStringLiteral("y")).toDouble(),
        obj.value(QStringLiteral("w")).toDouble(),
        obj.value(QStringLiteral("h")).toDouble(),
        obj.value(QStringLiteral("z")).toInt(),
        obj.value(QStringLiteral("visible")).toBool(),
        obj.value(QStringLiteral("minimized")).toBool(),
        obj.value(QStringLiteral("fullScreen")).toBool()
    );
}

void SnowEngine::removeWindowById(const QString &id) {
    auto it = m_windows.find(id);
    if (it != m_windows.end()) {
        if (it.value().visible && it.value().maxSnow() > 0.35) {
            shedAllSnowFromWindow(it.value(), 0.0, 0.0);
        }
        m_windows.erase(it);
    }
}

void SnowEngine::applyWindowData(TrackedWindow &win, double nx, double ny, double nw, double nh,
                                 int z, bool visible, bool minimized, bool fullScreen) {
    const qint64 nowMs = m_clock.elapsed();
    const bool wasVisible = win.visible;

    win.z = z;
    win.minimized = minimized;
    win.fullScreen = fullScreen;
    win.visible = visible && !minimized && !fullScreen && nw >= 60.0 && nh >= 40.0;

    if (wasVisible && !win.visible && win.maxSnow() > 0.35) {
        shedAllSnowFromWindow(win, 0.0, 0.0);
    }

    if (win.w != nw || win.snowHeights.empty()) {
        win.resizeBuckets(std::max(60.0, nw));
    }

    if (win.visible) {
        detectShake(win, nx, ny, nowMs);
    } else {
        win.hasPrevPos = false;
        win.dirX = 0;
        win.dirY = 0;
        win.shakeEnergy = 0.0;
        win.sloshVel = 0.0;
        win.liftY = 0.0;
        win.liftVy = 0.0;
    }

    win.x = nx;
    win.y = ny;
    win.w = nw;
    win.h = nh;
}

void SnowEngine::detectShake(TrackedWindow &win, double nx, double ny, qint64 nowMs) {
    if (!win.hasPrevPos) {
        win.hasPrevPos = true;
        win.prevX = nx;
        win.prevY = ny;
        win.anchorX = nx;
        win.extremeX = nx;
        win.anchorY = ny;
        win.extremeY = ny;
        win.lastMoveMs = nowMs;
        win.swingStartMsX = nowMs;
        win.swingStartMsY = nowMs;
        return;
    }

    const double dx = nx - win.prevX;
    const double dy = ny - win.prevY;
    const double dt = std::clamp((nowMs - win.lastMoveMs) / 1000.0, 0.010, 0.25);

    if (std::abs(dx) > 0.05 || std::abs(dy) > 0.05) {
        win.instVx = dx / dt;
        win.instVy = dy / dt;

        const double prevSmoothVx = win.smoothVx;
        const double prevSmoothVy = win.smoothVy;
        const double blend = std::min(1.0, dt * 24.0);
        win.smoothVx += (win.instVx - win.smoothVx) * blend;
        win.smoothVy += (win.instVy - win.smoothVy) * blend;

        const double dvx = win.smoothVx - prevSmoothVx;
        const double dvy = win.smoothVy - prevSmoothVy;

        // Inertial shear wobble & slosh impulse (with static friction threshold so slow drags stay calm)
        win.shearOffset = std::clamp(win.shearOffset - dx * 0.16, -11.0, 11.0);
        if (std::abs(dvx) > 95.0) {
            win.sloshVel = std::clamp(win.sloshVel - dvx * 0.48, -460.0, 460.0);
        }
        // Vertical snap downward causes snow to lift slightly off the window frame
        if (dvy > 180.0 && win.maxSnow() > 1.0) {
            win.liftVy = std::clamp(win.liftVy - dvy * 0.22, -220.0, 80.0);
        } else if (dvy < -260.0 && win.maxSnow() > 1.0) {
            // Sudden upward snap compresses/shatters snow into powder & chunks
            win.shakeEnergy += 0.35;
        }
    }

    // Horizontal swing-reversal shake detector
    constexpr double kStartSwingThreshold = 8.0;
    constexpr double kReversalThreshold = 10.0;
    if (win.dirX == 0) {
        if (std::abs(nx - win.anchorX) >= kStartSwingThreshold) {
            win.dirX = (nx > win.anchorX) ? 1 : -1;
            win.extremeX = nx;
            win.swingStartMsX = nowMs;
        }
    } else if (win.dirX > 0) {
        if (nx > win.extremeX) {
            win.extremeX = nx;
        } else if (win.extremeX - nx >= kReversalThreshold) {
            const double swing = win.extremeX - win.anchorX;
            const double swingDt = std::max(0.045, (nowMs - win.swingStartMsX) / 1000.0);
            if (swingDt < 0.55) {
                const double ampFactor = std::clamp(swing / 32.0, 0.5, 2.5);
                const double speedFactor = std::clamp(0.42 / swingDt, 0.5, 2.6);
                const double burst = 0.55 * ampFactor * speedFactor;
                win.shakeEnergy += burst;
                win.sloshVel = std::clamp(win.sloshVel + 160.0 * ampFactor, -480.0, 480.0);
                if (win.shakeEnergy > kShakeThreshold && win.maxSnow() > 0.25) {
                    const int chunks = std::clamp(static_cast<int>(std::round(1.5 + burst * 2.2)), 1, 5);
                    fractureAndShed(win, chunks, std::clamp(burst * 0.45, 0.35, 0.95), win.smoothVx, win.smoothVy);
                }
            }
            win.dirX = -1;
            win.anchorX = win.extremeX;
            win.extremeX = nx;
            win.swingStartMsX = nowMs;
        }
    } else {
        if (nx < win.extremeX) {
            win.extremeX = nx;
        } else if (nx - win.extremeX >= kReversalThreshold) {
            const double swing = win.anchorX - win.extremeX;
            const double swingDt = std::max(0.045, (nowMs - win.swingStartMsX) / 1000.0);
            if (swingDt < 0.55) {
                const double ampFactor = std::clamp(swing / 32.0, 0.5, 2.5);
                const double speedFactor = std::clamp(0.42 / swingDt, 0.5, 2.6);
                const double burst = 0.55 * ampFactor * speedFactor;
                win.shakeEnergy += burst;
                win.sloshVel = std::clamp(win.sloshVel - 160.0 * ampFactor, -480.0, 480.0);
                if (win.shakeEnergy > kShakeThreshold && win.maxSnow() > 0.25) {
                    const int chunks = std::clamp(static_cast<int>(std::round(1.5 + burst * 2.2)), 1, 5);
                    fractureAndShed(win, chunks, std::clamp(burst * 0.45, 0.35, 0.95), win.smoothVx, win.smoothVy);
                }
            }
            win.dirX = 1;
            win.anchorX = win.extremeX;
            win.extremeX = nx;
            win.swingStartMsX = nowMs;
        }
    }

    // Vertical swing-reversal shake detector
    if (win.dirY == 0) {
        if (std::abs(ny - win.anchorY) >= kStartSwingThreshold) {
            win.dirY = (ny > win.anchorY) ? 1 : -1;
            win.extremeY = ny;
            win.swingStartMsY = nowMs;
        }
    } else if (win.dirY > 0) {
        if (ny > win.extremeY) {
            win.extremeY = ny;
        } else if (win.extremeY - ny >= kReversalThreshold) {
            const double swing = win.extremeY - win.anchorY;
            const double swingDt = std::max(0.045, (nowMs - win.swingStartMsY) / 1000.0);
            if (swingDt < 0.55) {
                const double ampFactor = std::clamp(swing / 28.0, 0.5, 2.5);
                const double speedFactor = std::clamp(0.42 / swingDt, 0.5, 2.6);
                const double burst = 0.55 * ampFactor * speedFactor;
                win.shakeEnergy += burst;
                win.liftVy = std::clamp(win.liftVy - 90.0 * ampFactor, -220.0, 80.0);
                if (win.shakeEnergy > kShakeThreshold && win.maxSnow() > 0.25) {
                    const int chunks = std::clamp(static_cast<int>(std::round(1.5 + burst * 2.2)), 1, 5);
                    fractureAndShed(win, chunks, std::clamp(burst * 0.45, 0.35, 0.95), win.smoothVx, win.smoothVy);
                }
            }
            win.dirY = -1;
            win.anchorY = win.extremeY;
            win.extremeY = ny;
            win.swingStartMsY = nowMs;
        }
    } else {
        if (ny < win.extremeY) {
            win.extremeY = ny;
        } else if (ny - win.extremeY >= kReversalThreshold) {
            const double swing = win.anchorY - win.extremeY;
            const double swingDt = std::max(0.045, (nowMs - win.swingStartMsY) / 1000.0);
            if (swingDt < 0.55) {
                const double ampFactor = std::clamp(swing / 28.0, 0.5, 2.5);
                const double speedFactor = std::clamp(0.42 / swingDt, 0.5, 2.6);
                const double burst = 0.55 * ampFactor * speedFactor;
                win.shakeEnergy += burst;
                if (win.shakeEnergy > kShakeThreshold && win.maxSnow() > 0.25) {
                    const int chunks = std::clamp(static_cast<int>(std::round(1.5 + burst * 2.2)), 1, 5);
                    fractureAndShed(win, chunks, std::clamp(burst * 0.45, 0.35, 0.95), win.smoothVx, win.smoothVy);
                }
            }
            win.dirY = 1;
            win.anchorY = win.extremeY;
            win.extremeY = ny;
            win.swingStartMsY = nowMs;
        }
    }

    win.shakeEnergy = std::min(win.shakeEnergy, 6.5);
    win.prevX = nx;
    win.prevY = ny;
    win.lastMoveMs = nowMs;
}

void SnowEngine::emitPowderBurst(const TrackedWindow &win, double worldX, double worldY,
                                 int count, double baseVx, double baseVy) {
    for (int k = 0; k < count; ++k) {
        if (static_cast<int>(m_particles.size()) >= kMaxParticles) return;
        DislodgedParticle p;
        p.kind = ParticleKind::Powder;
        p.x = worldX + randRange(-8.0, 8.0);
        p.y = worldY + randRange(-5.0, 3.0);
        p.prevY = p.y;
        p.vx = baseVx + randRange(-95.0, 95.0);
        p.vy = baseVy - randRange(10.0, 75.0);
        p.radius = randRange(2.2, 4.2);
        p.alpha = randRange(0.40, 0.72);
        p.drag = randRange(3.2, 5.2);
        p.gravityScale = randRange(0.28, 0.52);
        p.maxLife = randRange(1.4, 2.8);
        p.ignoreWindowId = win.id;
        p.ignoreTimer = 0.35;
        m_particles.push_back(p);
    }
}

void SnowEngine::fractureAndShed(TrackedWindow &win, int numChunks, double tearIntensity,
                                 double impulseVx, double impulseVy) {
    const int n = static_cast<int>(win.snowHeights.size());
    if (n == 0) return;

    win.ignoreDropTimer = 0.40;
    const double clampedVx = std::clamp(impulseVx, -1200.0, 1200.0);
    const double clampedVy = std::clamp(impulseVy, -900.0, 900.0);
    const double inertVx = win.sloshVel * 0.65 - clampedVx * 0.32;
    const double inertVy = -std::abs(clampedVy) * 0.14;

    // Collect indices that actually have snow
    std::vector<int> nonEmpty;
    nonEmpty.reserve(n);
    for (int i = 0; i < n; ++i) {
        if (win.snowHeights[i] > 0.25) {
            nonEmpty.push_back(i);
        }
    }
    if (nonEmpty.empty()) return;

    // If very little snow remains, clear the last wispy bits cleanly into powder/flakes
    if (static_cast<int>(nonEmpty.size()) <= 4 || win.maxSnow() < 1.3) {
        shedAllSnowFromWindow(win, impulseVx, impulseVy);
        return;
    }

    // 1. Continuous powder mist puffing off random crests along the snowdrift
    const int powderPuffs = std::clamp(numChunks * 2, 2, 10);
    for (int p = 0; p < powderPuffs; ++p) {
        const int idx = nonEmpty[randInt(0, static_cast<int>(nonEmpty.size()) - 1)];
        const double h = win.snowHeights[idx];
        const double shave = std::min(h, randRange(0.25, 0.85) * tearIntensity);
        win.snowHeights[idx] -= shave;
        const double wx = win.x + (idx + 0.5) * TrackedWindow::kBucketWidth;
        const double wy = win.y + win.liftY - h;
        emitPowderBurst(win, wx, wy, 1, inertVx * 0.7, inertVy - 15.0);
    }

    // 2. Break off uneven cohesive chunks along fracture segments
    for (int c = 0; c < numChunks; ++c) {
        if (nonEmpty.empty()) break;

        // Bias slightly toward edges or thicker crests
        const int centerPick = nonEmpty[randInt(0, static_cast<int>(nonEmpty.size()) - 1)];
        const int halfSeg = randInt(2, 6);
        const int left = std::max(0, centerPick - halfSeg);
        const int right = std::min(n - 1, centerPick + halfSeg);

        double chunkVol = 0.0;
        double weightedX = 0.0;
        double maxLocalH = 0.0;

        for (int i = left; i <= right; ++i) {
            const double h = win.snowHeights[i];
            if (h <= 0.05) continue;

            // Jagged fracture profile: clean break in center, tapering at segment edges
            const double distNorm = std::abs(i - centerPick) / std::max(1.0, static_cast<double>(halfSeg));
            const double tearFrac = std::clamp((1.0 - distNorm * 0.35) * randRange(0.65, 1.0) * (0.65 + 0.45 * tearIntensity), 0.35, 1.0);
            const double removed = (h < 0.8) ? h : (h * tearFrac);

            win.snowHeights[i] = std::max(0.0, h - removed);
            chunkVol += removed;
            weightedX += removed * (win.x + (i + 0.5) * TrackedWindow::kBucketWidth);
            maxLocalH = std::max(maxLocalH, h);
        }

        if (chunkVol < 0.8) continue;
        const double spawnX = weightedX / chunkVol;
        const double spawnY = win.y + win.liftY - maxLocalH * 0.6;

        // Spawn 1–2 cohesive tumbling snow clumps from the broken segment
        const int clumpsFromSeg = (chunkVol > 14.0) ? 2 : 1;
        for (int k = 0; k < clumpsFromSeg; ++k) {
            if (static_cast<int>(m_particles.size()) >= kMaxParticles) break;
            DislodgedParticle clump;
            clump.kind = ParticleKind::Clump;
            clump.x = spawnX + randRange(-10.0, 10.0);
            clump.y = spawnY + randRange(-3.0, 2.0);
            clump.prevY = clump.y;
            clump.vx = inertVx + randRange(-115.0, 115.0);
            clump.vy = inertVy - randRange(25.0, 125.0);
            clump.radius = std::clamp(3.2 + std::sqrt(chunkVol / clumpsFromSeg) * 0.65, 3.4, 8.2);
            clump.alpha = randRange(0.88, 0.99);
            clump.rotation = randRange(0.0, 6.28318);
            clump.rotSpeed = randRange(-7.5, 7.5);
            clump.drag = randRange(0.75, 1.25);
            clump.gravityScale = randRange(0.95, 1.25);
            clump.shapeSeed = randInt(0, 10000);
            clump.maxLife = randRange(4.0, 7.0);
            clump.ignoreWindowId = win.id;
            clump.ignoreTimer = 0.45;
            m_particles.push_back(clump);
        }

        // Spawn 2–4 medium flakes & powder trailing behind the broken chunk
        const int trailing = randInt(2, 4);
        for (int k = 0; k < trailing; ++k) {
            if (static_cast<int>(m_particles.size()) >= kMaxParticles) break;
            DislodgedParticle fl;
            fl.kind = (k % 2 == 0) ? ParticleKind::Flake : ParticleKind::Powder;
            fl.x = spawnX + randRange(-16.0, 16.0);
            fl.y = spawnY + randRange(-6.0, 4.0);
            fl.prevY = fl.y;
            fl.vx = inertVx * 0.85 + randRange(-140.0, 140.0);
            fl.vy = inertVy - randRange(15.0, 95.0);
            fl.radius = (fl.kind == ParticleKind::Flake) ? randRange(2.0, 3.6) : randRange(2.6, 4.5);
            fl.alpha = (fl.kind == ParticleKind::Flake) ? randRange(0.75, 0.95) : randRange(0.45, 0.72);
            fl.drag = (fl.kind == ParticleKind::Flake) ? randRange(1.6, 2.4) : randRange(3.4, 5.2);
            fl.gravityScale = (fl.kind == ParticleKind::Flake) ? randRange(0.65, 0.9) : randRange(0.3, 0.55);
            fl.maxLife = randRange(2.0, 5.0);
            fl.ignoreWindowId = win.id;
            fl.ignoreTimer = 0.42;
            m_particles.push_back(fl);
        }
    }
}

void SnowEngine::shedAllSnowFromWindow(TrackedWindow &win, double impulseVx, double impulseVy) {
    if (win.snowHeights.empty()) return;
    win.ignoreDropTimer = 0.45;

    const int n = static_cast<int>(win.snowHeights.size());
    double pendingVolume = 0.0;
    const double clampedVx = std::clamp(impulseVx, -1200.0, 1200.0);
    const double clampedVy = std::clamp(impulseVy, -900.0, 900.0);

    for (int i = 0; i < n; ++i) {
        const double h = win.snowHeights[i];
        win.snowHeights[i] = 0.0;
        if (h <= 0.05) continue;

        pendingVolume += h;
        if (pendingVolume >= 2.8 && static_cast<int>(m_particles.size()) < kMaxParticles) {
            DislodgedParticle p;
            const bool isClump = pendingVolume >= 6.0 && randRange(0.0, 1.0) < 0.45;
            p.kind = isClump ? ParticleKind::Clump : ParticleKind::Flake;
            p.x = win.x + (i + 0.5) * TrackedWindow::kBucketWidth + randRange(-4.0, 4.0);
            p.y = win.y + win.liftY - randRange(1.0, std::max(2.0, h * 0.85));
            p.prevY = p.y;
            p.vx = win.sloshVel * 0.5 - clampedVx * 0.25 + randRange(-110.0, 110.0);
            p.vy = -std::abs(clampedVy) * 0.12 - randRange(15.0, 105.0);
            p.radius = isClump
                ? std::clamp(3.0 + std::sqrt(pendingVolume) * 0.7, 3.2, 7.2)
                : std::clamp(2.0 + std::sqrt(pendingVolume) * 0.5, 2.0, 4.2);
            p.alpha = randRange(0.80, 0.98);
            p.rotation = randRange(0.0, 6.28318);
            p.rotSpeed = randRange(-6.0, 6.0);
            p.drag = isClump ? randRange(0.8, 1.3) : randRange(1.6, 2.5);
            p.gravityScale = isClump ? randRange(0.95, 1.2) : randRange(0.7, 0.95);
            p.shapeSeed = randInt(0, 10000);
            p.maxLife = randRange(3.5, 6.5);
            p.ignoreWindowId = win.id;
            p.ignoreTimer = 0.45;
            m_particles.push_back(p);
            pendingVolume = 0.0;
        }
    }
}

void SnowEngine::advectSnowpack(TrackedWindow &win, double dt) {
    const int n = static_cast<int>(win.snowHeights.size());
    if (n < 3) return;

    // Friction resists small sloshes; strong inertia causes snow to physically slide along the titlebar
    if (std::abs(win.sloshVel) < 18.0) {
        win.sloshVel *= std::exp(-dt * 12.0);
        return;
    }

    win.advectAccum += (win.sloshVel * dt) / TrackedWindow::kBucketWidth;
    const int steps = static_cast<int>(std::trunc(win.advectAccum));
    if (steps != 0) {
        win.advectAccum -= steps;
        const int dir = (steps > 0) ? 1 : -1;
        const int count = std::min(std::abs(steps), 6);

        for (int s = 0; s < count; ++s) {
            double spilled = 0.0;
            if (dir > 0) {
                spilled = win.snowHeights[n - 1];
                for (int i = n - 1; i > 0; --i) {
                    const double flow = win.snowHeights[i - 1] * 0.62;
                    win.snowHeights[i - 1] -= flow;
                    win.snowHeights[i] = std::min(TrackedWindow::kMaxSnowHeight, win.snowHeights[i] + flow);
                }
            } else {
                spilled = win.snowHeights[0];
                for (int i = 0; i < n - 1; ++i) {
                    const double flow = win.snowHeights[i + 1] * 0.62;
                    win.snowHeights[i + 1] -= flow;
                    win.snowHeights[i] = std::min(TrackedWindow::kMaxSnowHeight, win.snowHeights[i] + flow);
                }
            }

            if (spilled > 0.65 && static_cast<int>(m_particles.size()) < kMaxParticles) {
                const double edgeX = (dir > 0) ? (win.x + win.w - 3.0) : (win.x + 3.0);
                DislodgedParticle p;
                p.kind = (spilled > 3.0) ? ParticleKind::Clump : ParticleKind::Flake;
                p.x = edgeX;
                p.y = win.y + win.liftY - spilled * 0.5;
                p.prevY = p.y;
                p.vx = win.sloshVel * 0.85 + dir * randRange(25.0, 85.0);
                p.vy = randRange(-25.0, 20.0);
                p.radius = std::clamp(2.4 + std::sqrt(spilled) * 0.8, 2.4, 6.2);
                p.rotation = randRange(0.0, 6.28318);
                p.rotSpeed = dir * randRange(3.0, 8.0);
                p.drag = (p.kind == ParticleKind::Clump) ? 0.95 : 1.9;
                p.gravityScale = 1.05;
                p.shapeSeed = randInt(0, 10000);
                p.ignoreWindowId = win.id;
                p.ignoreTimer = 0.35;
                m_particles.push_back(p);
                if (dir > 0) win.snowHeights[n - 1] *= 0.45;
                else win.snowHeights[0] *= 0.45;
            }
        }
    }

    win.sloshVel *= std::exp(-dt * 6.5);
}

bool SnowEngine::isOccludedAt(double worldX, double worldY, int targetZ) const {
    for (auto it = m_windows.constBegin(); it != m_windows.constEnd(); ++it) {
        const TrackedWindow &other = it.value();
        if (!other.visible || other.z <= targetZ) continue;
        if (worldX >= other.x && worldX <= other.x + other.w &&
            worldY >= other.y && worldY <= other.y + other.h) {
            return true;
        }
    }
    return false;
}

void SnowEngine::depositSnowOnWindow(TrackedWindow &win, double worldX, double amount) {
    if (win.snowHeights.empty()) return;
    const int n = static_cast<int>(win.snowHeights.size());
    const int idx = std::clamp(static_cast<int>((worldX - win.x) / TrackedWindow::kBucketWidth), 0, n - 1);

    static constexpr double kKernel[5] = {0.10, 0.22, 0.36, 0.22, 0.10};
    for (int k = -2; k <= 2; ++k) {
        const int j = idx + k;
        if (j >= 0 && j < n) {
            win.snowHeights[j] = std::min(TrackedWindow::kMaxSnowHeight, win.snowHeights[j] + amount * kKernel[k + 2]);
        }
    }
}

void SnowEngine::relaxSnowdrift(TrackedWindow &win, double dt) {
    const int n = static_cast<int>(win.snowHeights.size());
    if (n < 3) return;

    advectSnowpack(win, dt);

    // Gentle slope relaxation (avalanche smoothing)
    constexpr double kMaxSlope = 1.35;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < n - 1; ++i) {
            const double diff = win.snowHeights[i] - win.snowHeights[i + 1];
            if (diff > kMaxSlope) {
                const double flow = (diff - kMaxSlope) * 0.32;
                win.snowHeights[i] -= flow;
                win.snowHeights[i + 1] += flow;
            } else if (-diff > kMaxSlope) {
                const double flow = (-diff - kMaxSlope) * 0.32;
                win.snowHeights[i + 1] -= flow;
                win.snowHeights[i] += flow;
            }
        }
    }

    // Taper smoothly near rounded window corners and spill excess off edges
    auto handleEdge = [&](int edgeIdx, double cap, double edgeX) {
        if (win.snowHeights[edgeIdx] > cap) {
            const double excess = win.snowHeights[edgeIdx] - cap;
            win.snowHeights[edgeIdx] = cap;
            if (excess > 0.65 && static_cast<int>(m_particles.size()) < kMaxParticles) {
                DislodgedParticle p;
                p.kind = ParticleKind::Flake;
                p.x = edgeX + randRange(-2.0, 2.0);
                p.y = win.y - cap * 0.5;
                p.prevY = p.y;
                p.vx = (edgeIdx == 0 ? -1.0 : 1.0) * randRange(12.0, 35.0);
                p.vy = randRange(10.0, 35.0);
                p.radius = randRange(1.8, 3.0);
                p.ignoreWindowId = win.id;
                p.ignoreTimer = 0.25;
                m_particles.push_back(p);
            }
        }
    };
    handleEdge(0, 2.0, win.x + 2.0);
    handleEdge(n - 1, 2.0, win.x + win.w - 2.0);
    if (n > 4) {
        win.snowHeights[1] = std::min(win.snowHeights[1], std::max(5.0, win.snowHeights[2] * 0.80));
        win.snowHeights[n - 2] = std::min(win.snowHeights[n - 2], std::max(5.0, win.snowHeights[n - 3] * 0.80));
    }

    // Vertical lift spring/gravity back onto titlebar
    if (win.liftY < 0.0 || std::abs(win.liftVy) > 0.5) {
        win.liftVy += 420.0 * dt;
        win.liftY += win.liftVy * dt;
        if (win.liftY >= 0.0) {
            if (win.liftVy > 95.0 && win.maxSnow() > 1.5) {
                // Snowpack slaps back onto titlebar and puffs/fractures slightly
                fractureAndShed(win, 1, 0.45, win.smoothVx, win.smoothVy);
            }
            win.liftY = 0.0;
            win.liftVy = 0.0;
        }
        win.liftY = std::max(win.liftY, -18.0);
    }

    // Decay shake energy and shear offset
    win.shakeEnergy *= std::exp(-dt * 4.0);
    if (win.shakeEnergy < 0.02) win.shakeEnergy = 0.0;

    win.shearOffset *= std::exp(-dt * 11.0);
    if (std::abs(win.shearOffset) < 0.05) win.shearOffset = 0.0;

    if (win.ignoreDropTimer > 0.0) {
        win.ignoreDropTimer = std::max(0.0, win.ignoreDropTimer - dt);
    }

    // Continuous stochastic chunk breaking & powder while shaking vigorously
    if ((win.shakeEnergy > kShakeThreshold || std::abs(win.sloshVel) > 175.0) && win.maxSnow() > 0.25) {
        const double agitation = std::max(win.shakeEnergy - kShakeThreshold, std::abs(win.sloshVel) / 220.0);
        if (randRange(0.0, 1.0) < std::clamp(agitation * 14.0 * dt, 0.15, 0.95)) {
            const int chunks = std::clamp(static_cast<int>(std::round(1.0 + agitation * 1.4)), 1, 4);
            fractureAndShed(win, chunks, std::clamp(agitation * 0.48, 0.35, 0.95), win.smoothVx, win.smoothVy);
        }
    }
}

void SnowEngine::relaxBottomDrift() {
    const int n = static_cast<int>(m_bottomDrift.size());
    if (n < 2) return;
    constexpr double kMaxSlope = 1.1;
    for (int i = 0; i < n - 1; ++i) {
        const double diff = m_bottomDrift[i] - m_bottomDrift[i + 1];
        if (diff > kMaxSlope) {
            const double flow = (diff - kMaxSlope) * 0.35;
            m_bottomDrift[i] -= flow;
            m_bottomDrift[i + 1] += flow;
        } else if (-diff > kMaxSlope) {
            const double flow = (-diff - kMaxSlope) * 0.35;
            m_bottomDrift[i + 1] -= flow;
            m_bottomDrift[i] += flow;
        }
    }
}

std::vector<const TrackedWindow *> SnowEngine::sortedVisibleWindows() const {
    std::vector<const TrackedWindow *> out;
    out.reserve(m_windows.size());
    for (auto it = m_windows.constBegin(); it != m_windows.constEnd(); ++it) {
        if (it.value().visible) {
            out.push_back(&it.value());
        }
    }
    std::sort(out.begin(), out.end(), [](const TrackedWindow *a, const TrackedWindow *b) {
        return a->z < b->z;
    });
    return out;
}

QRegion SnowEngine::visibleClipForWindow(const TrackedWindow *target, const QRect &screenRect) const {
    QRegion region(screenRect);
    for (auto it = m_windows.constBegin(); it != m_windows.constEnd(); ++it) {
        const TrackedWindow &other = it.value();
        if (!other.visible || other.z <= target->z) continue;
        const QRect otherRect = other.rect().toAlignedRect().intersected(screenRect);
        if (!otherRect.isEmpty()) {
            region -= otherRect;
        }
    }
    return region;
}

void SnowEngine::step(double dt) {
    dt = std::clamp(dt, 0.001, 0.05);
    m_simTime += dt;

    const double targetWind = 10.0 * std::sin(m_simTime * 0.23) + 6.0 * std::sin(m_simTime * 0.57 + 1.2);
    m_wind += (targetWind - m_wind) * std::min(1.0, dt * 1.5);

    int targetFlakes = 0;
    if (m_enabled) {
        if (m_intensity == SnowIntensity::Light) targetFlakes = 120;
        else if (m_intensity == SnowIntensity::Medium) targetFlakes = 250;
        else targetFlakes = 460;
    }

    while (static_cast<int>(m_flakes.size()) < targetFlakes) {
        spawnFlake(false);
    }

    std::vector<TrackedWindow *> frontToBack;
    frontToBack.reserve(m_windows.size());
    for (auto it = m_windows.begin(); it != m_windows.end(); ++it) {
        if (it.value().visible) {
            frontToBack.push_back(&it.value());
        }
    }
    std::sort(frontToBack.begin(), frontToBack.end(), [](const TrackedWindow *a, const TrackedWindow *b) {
        return a->z > b->z;
    });

    // Update falling snowflakes
    for (size_t i = 0; i < m_flakes.size();) {
        Snowflake &f = m_flakes[i];
        f.prevY = f.y;
        const double swayVx = f.swayAmp * std::cos(m_simTime * f.swayFreq + f.swayPhase);
        f.x += (m_wind + swayVx) * dt;
        f.y += f.fallSpeed * dt;

        if (f.x < m_bounds.left() - 60.0) f.x = m_bounds.right() + 55.0;
        else if (f.x > m_bounds.right() + 60.0) f.x = m_bounds.left() - 55.0;

        bool landed = false;
        if (m_accumulateOnWindows && f.y >= m_bounds.top()) {
            for (TrackedWindow *win : frontToBack) {
                if (win->ignoreDropTimer > 0.0) continue;
                if (f.x < win->x + 3.0 || f.x > win->x + win->w - 3.0) continue;

                const int bucket = std::clamp(
                    static_cast<int>((f.x - win->x) / TrackedWindow::kBucketWidth),
                    0,
                    static_cast<int>(win->snowHeights.size()) - 1
                );
                const double surfaceY = win->y - win->snowHeights[bucket] * 0.85;
                if (f.prevY <= surfaceY + 2.0 && f.y >= surfaceY) {
                    if (!isOccludedAt(f.x, win->y - 1.0, win->z)) {
                        const double deposit = 1.6 + f.radius * 0.95;
                        depositSnowOnWindow(*win, f.x, deposit);
                        landed = true;
                        break;
                    }
                }
            }
        }

        if (!landed && m_bottomDriftEnabled && f.y >= m_bounds.bottom() - 2.0) {
            const int bIdx = std::clamp(
                static_cast<int>((f.x - m_bounds.left()) / TrackedWindow::kBucketWidth),
                0,
                static_cast<int>(m_bottomDrift.size()) - 1
            );
            if (!isOccludedAt(f.x, m_bounds.bottom() - 2.0, -999999)) {
                static constexpr double kBotKernel[3] = {0.25, 0.50, 0.25};
                for (int k = -1; k <= 1; ++k) {
                    const int j = bIdx + k;
                    if (j >= 0 && j < static_cast<int>(m_bottomDrift.size())) {
                        m_bottomDrift[j] = std::min(22.0, m_bottomDrift[j] + (1.2 + f.radius * 0.6) * kBotKernel[k + 1]);
                    }
                }
                landed = true;
            }
        }

        if (landed || f.y > m_bounds.bottom() + 20.0) {
            if (m_enabled && static_cast<int>(m_flakes.size()) <= targetFlakes) {
                f.x = randRange(m_bounds.left() - 60.0, m_bounds.right() + 60.0);
                f.y = m_bounds.top() - randRange(4.0, 32.0);
                f.prevY = f.y;
                ++i;
            } else {
                m_flakes[i] = m_flakes.back();
                m_flakes.pop_back();
            }
        } else {
            ++i;
        }
    }

    // Update shaken-off particles (clumps, flakes, powder mist)
    for (size_t i = 0; i < m_particles.size();) {
        DislodgedParticle &p = m_particles[i];
        p.prevY = p.y;
        p.life += dt;
        if (p.ignoreTimer > 0.0) {
            p.ignoreTimer = std::max(0.0, p.ignoreTimer - dt);
        }

        const double windFactor = (p.kind == ParticleKind::Powder) ? 1.15 : 0.45;
        p.vx += (m_wind * windFactor - p.vx * p.drag) * dt;
        p.vy += (kGravity * p.gravityScale - p.vy * (p.drag * 0.38)) * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.rotation += p.rotSpeed * dt;

        bool landed = false;
        if (m_accumulateOnWindows && p.vy > 0.0 && p.kind != ParticleKind::Powder) {
            for (TrackedWindow *win : frontToBack) {
                if (p.ignoreTimer > 0.0 && win->id == p.ignoreWindowId) continue;
                if (win->ignoreDropTimer > 0.0) continue;
                if (p.x < win->x + 3.0 || p.x > win->x + win->w - 3.0) continue;

                const int bucket = std::clamp(
                    static_cast<int>((p.x - win->x) / TrackedWindow::kBucketWidth),
                    0,
                    static_cast<int>(win->snowHeights.size()) - 1
                );
                const double surfaceY = win->y - win->snowHeights[bucket] * 0.85;
                if (p.prevY <= surfaceY + 4.5 && p.y >= surfaceY) {
                    if (!isOccludedAt(p.x, win->y - 1.0, win->z)) {
                        const double depositAmt = (p.kind == ParticleKind::Clump) ? (p.radius * 1.15) : (p.radius * 0.75);
                        depositSnowOnWindow(*win, p.x, depositAmt);

                        // Big clump splashes into tiny powder puffs on impact
                        if (p.kind == ParticleKind::Clump && p.vy > 110.0) {
                            emitPowderBurst(*win, p.x, surfaceY, 3, p.vx * 0.25, -std::min(65.0, p.vy * 0.22));
                        }
                        landed = true;
                        break;
                    }
                }
            }
        }

        if (landed || p.y > m_bounds.bottom() + 25.0 || p.life >= p.maxLife) {
            m_particles[i] = m_particles.back();
            m_particles.pop_back();
        } else {
            ++i;
        }
    }

    // Relax snowdrifts and decay shake state
    for (auto it = m_windows.begin(); it != m_windows.end(); ++it) {
        if (it.value().visible) {
            relaxSnowdrift(it.value(), dt);
        }
    }
    if (m_bottomDriftEnabled) {
        relaxBottomDrift();
    }
}

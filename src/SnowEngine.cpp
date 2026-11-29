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

    while (static_cast<int>(m_flakes.size()) < m_flakeCount) {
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
    m_intensity = intensity;
    int count = 300;
    if (intensity == SnowIntensity::Light) count = 140;
    else if (intensity == SnowIntensity::Blizzard) count = 650;
    setFlakeCount(count);
}

void SnowEngine::setFlakeCount(int count) {
    const int clamped = std::clamp(count, 0, 50000);
    if (clamped <= 190) m_intensity = SnowIntensity::Light;
    else if (clamped <= 450) m_intensity = SnowIntensity::Medium;
    else m_intensity = SnowIntensity::Blizzard;

    if (m_flakeCount != clamped) {
        m_flakeCount = clamped;
        if (m_enabled) {
            while (static_cast<int>(m_flakes.size()) < m_flakeCount) {
                spawnFlake(true);
            }
            if (static_cast<int>(m_flakes.size()) > m_flakeCount) {
                m_flakes.resize(static_cast<size_t>(m_flakeCount));
            }
        }
        emit stateChanged();
    } else {
        emit stateChanged();
    }
}

void SnowEngine::setFallAngleDeg(double angleDeg) {
    const double clamped = std::clamp(angleDeg, -60.0, 60.0);
    if (std::abs(m_fallAngleDeg - clamped) < 0.01) return;
    m_fallAngleDeg = clamped;
    emit stateChanged();
}

void SnowEngine::setSpeedMultiplier(double multiplier) {
    const double clamped = std::clamp(multiplier, 0.25, 3.0);
    if (std::abs(m_speedMultiplier - clamped) < 0.005) return;
    m_speedMultiplier = clamped;
    emit stateChanged();
}

void SnowEngine::setMotionBlur(double blur) {
    const double clamped = std::clamp(blur, 0.0, 1.0);
    if (std::abs(m_motionBlur - clamped) < 0.005) return;
    m_motionBlur = clamped;
    emit stateChanged();
}

void SnowEngine::setWobblyWindowsEnabled(bool enabled) {
    if (m_wobblyWindowsEnabled == enabled) return;
    m_wobblyWindowsEnabled = enabled;
    if (!m_wobblyWindowsEnabled) {
        for (auto it = m_windows.begin(); it != m_windows.end(); ++it) {
            it.value().visualOffsetX = 0.0;
            it.value().visualOffsetY = 0.0;
            it.value().visualVelX = 0.0;
            it.value().visualVelY = 0.0;
            it.value().wobbleTimer = 0.0;
        }
    }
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
    emit stateChanged();
}

void SnowEngine::spawnFlake(bool randomY) {
    Snowflake f;
    f.x = randRange(m_bounds.left() - 60.0, m_bounds.right() + 60.0);
    f.y = randomY ? randRange(m_bounds.top(), m_bounds.bottom()) : (m_bounds.top() - randRange(4.0, 40.0));
    f.prevY = f.y;

    const double depth = randRange(0.0, 1.0);
    if (depth < 0.38) {
        // Distant fine snow mist
        f.spriteIndex = 0;
        f.radius = randRange(1.0, 1.7);
        f.fallSpeed = randRange(30.0, 52.0);
        f.alpha = randRange(0.30, 0.56);
        f.swayAmp = randRange(6.0, 14.0);
        f.rotSpeed = 0.0;
    } else if (depth < 0.70) {
        // Crisp midground flakes
        f.spriteIndex = 1;
        f.radius = randRange(1.9, 2.9);
        f.fallSpeed = randRange(56.0, 88.0);
        f.alpha = randRange(0.62, 0.88);
        f.swayAmp = randRange(12.0, 24.0);
        f.rotSpeed = 0.0;
    } else if (depth < 0.84) {
        // Soft fluffy flakes
        f.spriteIndex = 2;
        f.radius = randRange(2.8, 3.9);
        f.fallSpeed = randRange(76.0, 110.0);
        f.alpha = randRange(0.72, 0.92);
        f.swayAmp = randRange(18.0, 32.0);
        f.rotSpeed = 0.0;
    } else if (depth < 0.91) {
        // Foreground soft out-of-focus bokeh flakes
        f.spriteIndex = 3;
        f.radius = randRange(4.8, 7.6);
        f.fallSpeed = randRange(105.0, 148.0);
        f.alpha = randRange(0.26, 0.46);
        f.swayAmp = randRange(24.0, 42.0);
        f.rotSpeed = 0.0;
    } else {
        // Detailed tumbling crystal snowflakes (4 variants)
        f.spriteIndex = randInt(4, 7);
        f.radius = randRange(3.8, 5.8);
        f.fallSpeed = randRange(56.0, 92.0);
        f.alpha = randRange(0.72, 0.94);
        f.swayAmp = randRange(20.0, 36.0);
        f.rotSpeed = randRange(-1.7, 1.7);
    }

    if (m_intensity == SnowIntensity::Blizzard) {
        f.fallSpeed *= 1.38;
    }

    f.rotation = randRange(0.0, 6.28318);
    f.shimmerPhase = randRange(0.0, 6.28318);
    f.swayFreq = randRange(0.85, 2.2);
    f.swayPhase = randRange(0.0, 6.28318);
    m_flakes.push_back(f);
}

void SnowEngine::syncWindowsFromJson(const QString &json) {
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isArray()) return;

    const QJsonArray arr = doc.array();
    QSet<QString> seenWindows;
    QSet<QString> seenDocks;
    seenWindows.reserve(arr.size());

    for (const QJsonValue &val : arr) {
        if (!val.isObject()) continue;
        const QJsonObject obj = val.toObject();
        const QString id = obj.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) continue;

        const double nx = obj.value(QStringLiteral("x")).toDouble();
        const double ny = obj.value(QStringLiteral("y")).toDouble();
        const double nw = obj.value(QStringLiteral("w")).toDouble();
        const double nh = obj.value(QStringLiteral("h")).toDouble();
        const bool vis = obj.value(QStringLiteral("visible")).toBool();
        const bool min = obj.value(QStringLiteral("minimized")).toBool();
        const bool fs = obj.value(QStringLiteral("fullScreen")).toBool();
        const bool moving = obj.value(QStringLiteral("moving")).toBool();
        const bool resizing = obj.value(QStringLiteral("resizing")).toBool();

        if (obj.value(QStringLiteral("dock")).toBool()) {
            seenDocks.insert(id);
            if (vis && !min && !fs && nw > 10.0 && nh > 10.0) {
                m_docks[id] = QRectF(nx, ny, nw, nh);
            } else {
                m_docks.remove(id);
            }
            continue;
        }

        seenWindows.insert(id);
        TrackedWindow &win = m_windows[id];
        win.id = id;
        applyWindowData(win, nx, ny, nw, nh, obj.value(QStringLiteral("z")).toInt(), vis, min, fs, moving, resizing);
    }

    for (auto it = m_docks.begin(); it != m_docks.end();) {
        if (!seenDocks.contains(it.key())) {
            it = m_docks.erase(it);
        } else {
            ++it;
        }
    }

    for (auto it = m_windows.begin(); it != m_windows.end();) {
        if (!seenWindows.contains(it.key())) {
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

    const double nx = obj.value(QStringLiteral("x")).toDouble();
    const double ny = obj.value(QStringLiteral("y")).toDouble();
    const double nw = obj.value(QStringLiteral("w")).toDouble();
    const double nh = obj.value(QStringLiteral("h")).toDouble();
    const bool vis = obj.value(QStringLiteral("visible")).toBool();
    const bool min = obj.value(QStringLiteral("minimized")).toBool();
    const bool fs = obj.value(QStringLiteral("fullScreen")).toBool();
    const bool moving = obj.value(QStringLiteral("moving")).toBool();
    const bool resizing = obj.value(QStringLiteral("resizing")).toBool();

    if (obj.value(QStringLiteral("dock")).toBool()) {
        if (vis && !min && !fs && nw > 10.0 && nh > 10.0) {
            m_docks[id] = QRectF(nx, ny, nw, nh);
        } else {
            m_docks.remove(id);
        }
        return;
    }

    TrackedWindow &win = m_windows[id];
    win.id = id;
    applyWindowData(win, nx, ny, nw, nh, obj.value(QStringLiteral("z")).toInt(), vis, min, fs, moving, resizing);
}

void SnowEngine::removeWindowById(const QString &id) {
    m_docks.remove(id);
    auto it = m_windows.find(id);
    if (it != m_windows.end()) {
        if (it.value().visible && it.value().maxSnow() > 0.35) {
            shedAllSnowFromWindow(it.value(), 0.0, 0.0);
        }
        m_windows.erase(it);
    }
}

void SnowEngine::applyWindowData(TrackedWindow &win, double nx, double ny, double nw, double nh,
                                 int z, bool visible, bool minimized, bool fullScreen,
                                 bool moving, bool resizing) {
    const qint64 nowMs = m_clock.elapsed();
    const bool wasVisible = win.visible;
    const bool hadPos = win.hasPrevPos;
    const double oldX = win.x;
    const double oldY = win.y;
    const double oldW = win.w;

    win.prevFrameY = hadPos ? oldY : ny;
    win.z = z;
    win.minimized = minimized;
    win.fullScreen = fullScreen;
    win.moving = moving;
    win.resizing = resizing;
    win.visible = visible && !minimized && !fullScreen && nw >= 60.0 && nh >= 40.0;

    if (wasVisible && !win.visible && win.maxSnow() > 0.35) {
        shedAllSnowFromWindow(win, 0.0, 0.0);
    }

    if (win.w != nw || win.snowHeights.empty()) {
        win.resizeBuckets(std::max(60.0, nw));
    }

    if (win.visible) {
        detectShake(win, nx, ny, nowMs);

        if (m_wobblyWindowsEnabled && hadPos) {
            const double dx = nx - oldX;
            const double dy = ny - oldY;
            const double dw = nw - oldW;
            const bool movedOrResized = moving || resizing || std::abs(dx) >= 2.0 || std::abs(dy) >= 2.0 || std::abs(dw) >= 2.0;
            if (movedOrResized) {
                win.wobbleTimer = 0.55;
                // Follow KWin Wobbly Windows elastic lag so snow doesn't float ahead of the jelly edge
                win.visualOffsetX = std::clamp(win.visualOffsetX - dx * 0.42, -48.0, 48.0);
                win.visualOffsetY = std::clamp(win.visualOffsetY - dy * 0.42, -48.0, 48.0);

                // Sudden snap/maximize/resize wobbles loosen rigid snow into falling flakes
                if ((resizing && std::abs(dw) >= 8.0) || std::hypot(dx, dy) >= 28.0) {
                    if (win.maxSnow() > 0.35) {
                        fractureAndShed(win, 2, 0.55, win.smoothVx, win.smoothVy);
                    }
                }
            }
        }
    } else {
        win.hasPrevPos = false;
        win.prevFrameY = ny;
        win.dirX = 0;
        win.dirY = 0;
        win.shakeEnergy = 0.0;
        win.sloshVel = 0.0;
        win.liftY = 0.0;
        win.liftVy = 0.0;
        win.visualOffsetX = 0.0;
        win.visualOffsetY = 0.0;
        win.visualVelX = 0.0;
        win.visualVelY = 0.0;
        win.wobbleTimer = 0.0;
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
        // Vertical snap downward during a shake causes subtle snow lift off the titlebar
        if (dvy > 260.0 && win.shakeEnergy > kShakeThreshold * 0.75 && win.maxSnow() > 1.0) {
            win.liftVy = std::clamp(win.liftVy - dvy * 0.12, -95.0, 60.0);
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
            // Natural undulating drift height limit instead of a flat ceiling
            const double duneCap = std::min(
                TrackedWindow::kMaxSnowHeight,
                18.0 + 4.4 * std::sin(j * 0.13) + 3.1 * std::cos(j * 0.055 + 1.1)
            );
            win.snowHeights[j] = std::min(duneCap, win.snowHeights[j] + amount * kKernel[k + 2]);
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
        win.liftY = std::max(win.liftY, -4.5);
    }

    // Damped spring returning wobbly visual offset back to logical frameGeometry
    if (win.wobbleTimer > 0.0) {
        win.wobbleTimer = std::max(0.0, win.wobbleTimer - dt);
    }
    if (std::abs(win.visualOffsetX) > 0.02 || std::abs(win.visualOffsetY) > 0.02 ||
        std::abs(win.visualVelX) > 0.05 || std::abs(win.visualVelY) > 0.05) {
        const double springK = 150.0;
        const double springC = 19.0;
        const double ax = -springK * win.visualOffsetX - springC * win.visualVelX;
        const double ay = -springK * win.visualOffsetY - springC * win.visualVelY;
        win.visualVelX += ax * dt;
        win.visualVelY += ay * dt;
        win.visualOffsetX = std::clamp(win.visualOffsetX + win.visualVelX * dt, -48.0, 48.0);
        win.visualOffsetY = std::clamp(win.visualOffsetY + win.visualVelY * dt, -48.0, 48.0);
        if (std::abs(win.visualOffsetX) < 0.05 && std::abs(win.visualVelX) < 0.5) {
            win.visualOffsetX = 0.0;
            win.visualVelX = 0.0;
        }
        if (std::abs(win.visualOffsetY) < 0.05 && std::abs(win.visualVelY) < 0.5) {
            win.visualOffsetY = 0.0;
            win.visualVelY = 0.0;
        }
    }

    // Fast dragging with Wobbly Windows loosens rigid snow instead of leaving it detached
    if (m_wobblyWindowsEnabled && (win.moving || win.resizing) && win.maxSnow() > 0.35) {
        const double moveSpeed = std::hypot(win.smoothVx, win.smoothVy);
        if (moveSpeed > 220.0 && randRange(0.0, 1.0) < std::clamp(moveSpeed / 520.0 * 10.0 * dt, 0.05, 0.65)) {
            fractureAndShed(win, 1, 0.40, win.smoothVx, win.smoothVy);
        }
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

    const int targetFlakes = m_enabled ? m_flakeCount : 0;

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

    // Update falling snowflakes with configurable angle, speed, eddies & depth-scaled wind
    const double angleRad = m_fallAngleDeg * (3.14159265358979323846 / 180.0);
    const double sinA = std::sin(angleRad);
    const double cosA = std::cos(angleRad);

    for (size_t i = 0; i < m_flakes.size();) {
        Snowflake &f = m_flakes[i];
        f.prevY = f.y;

        const double baseSpeed = f.fallSpeed * m_speedMultiplier;
        const double swayVx = f.swayAmp * std::cos(m_simTime * f.swayFreq + f.swayPhase);
        const double eddy = 13.0 * std::sin(f.y * 0.0045 + f.x * 0.0025 + m_simTime * 0.65)
                          + 7.5 * std::cos(f.x * 0.005 - m_simTime * 0.9);
        const double windScale = 0.55 + f.radius * 0.14;

        f.vx = baseSpeed * sinA + (m_wind * windScale + swayVx + eddy) * std::sqrt(m_speedMultiplier);
        f.vy = std::max(12.0, baseSpeed * cosA + 6.0 * std::sin(m_simTime * f.swayFreq * 0.7 + f.swayPhase));

        f.x += f.vx * dt;
        f.y += f.vy * dt;
        f.rotation += f.rotSpeed * m_speedMultiplier * dt;

        if (f.x < m_bounds.left() - 60.0) f.x = m_bounds.right() + 55.0;
        else if (f.x > m_bounds.right() + 60.0) f.x = m_bounds.left() - 55.0;

        bool landed = false;
        if (m_accumulateOnWindows && f.y >= m_bounds.top()) {
            for (TrackedWindow *win : frontToBack) {
                if (win->ignoreDropTimer > 0.0) continue;
                if (m_wobblyWindowsEnabled && (win->resizing || win->wobbleTimer > 0.28)) continue;
                const double winVisualX = win->x + win->visualOffsetX;
                if (f.x < winVisualX + 3.0 || f.x > winVisualX + win->w - 3.0) continue;

                const int bucket = std::clamp(
                    static_cast<int>((f.x - winVisualX) / TrackedWindow::kBucketWidth),
                    0,
                    static_cast<int>(win->snowHeights.size()) - 1
                );
                const double surfaceY = win->y + win->liftY + win->visualOffsetY - win->snowHeights[bucket] * 0.85;
                const double prevSurfaceY = win->prevFrameY + win->liftY + win->visualOffsetY - win->snowHeights[bucket] * 0.85;
                const bool crossedTop = (f.prevY <= prevSurfaceY + 3.5 && f.y >= surfaceY);
                const bool sweptByRisingWindow = (win->y < win->prevFrameY && f.y >= surfaceY && f.y <= win->prevFrameY + 12.0);
                if (crossedTop || sweptByRisingWindow) {
                    if (!isOccludedAt(f.x, win->y - 1.0, win->z)) {
                        const double deposit = 1.6 + f.radius * 0.95;
                        depositSnowOnWindow(*win, f.x - win->visualOffsetX, deposit);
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
        const double angleWind = sinA * 120.0 * m_speedMultiplier;
        p.vx += ((m_wind + angleWind) * windFactor - p.vx * p.drag) * dt;
        p.vy += (kGravity * p.gravityScale - p.vy * (p.drag * 0.38)) * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.rotation += p.rotSpeed * dt;

        bool landed = false;
        if (m_accumulateOnWindows && p.vy > 0.0 && p.kind != ParticleKind::Powder) {
            for (TrackedWindow *win : frontToBack) {
                if (p.ignoreTimer > 0.0 && win->id == p.ignoreWindowId) continue;
                if (win->ignoreDropTimer > 0.0) continue;
                if (m_wobblyWindowsEnabled && (win->resizing || win->wobbleTimer > 0.28)) continue;
                const double winVisualX = win->x + win->visualOffsetX;
                if (p.x < winVisualX + 3.0 || p.x > winVisualX + win->w - 3.0) continue;

                const int bucket = std::clamp(
                    static_cast<int>((p.x - winVisualX) / TrackedWindow::kBucketWidth),
                    0,
                    static_cast<int>(win->snowHeights.size()) - 1
                );
                const double surfaceY = win->y + win->liftY + win->visualOffsetY - win->snowHeights[bucket] * 0.85;
                const double prevSurfaceY = win->prevFrameY + win->liftY + win->visualOffsetY - win->snowHeights[bucket] * 0.85;
                const bool crossedTop = (p.prevY <= prevSurfaceY + 4.5 && p.y >= surfaceY);
                const bool sweptByRisingWindow = (win->y < win->prevFrameY && p.y >= surfaceY && p.y <= win->prevFrameY + 12.0);
                if (crossedTop || sweptByRisingWindow) {
                    if (!isOccludedAt(p.x, win->y - 1.0, win->z)) {
                        const double depositAmt = (p.kind == ParticleKind::Clump) ? (p.radius * 1.15) : (p.radius * 0.75);
                        depositSnowOnWindow(*win, p.x - win->visualOffsetX, depositAmt);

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
            it.value().prevFrameY = it.value().y;
        }
    }
    if (m_bottomDriftEnabled) {
        relaxBottomDrift();
    }
    updateSnowmen(dt);
}

const TrackedWindow *SnowEngine::findWindowById(const QString &id) const {
    if (id.isEmpty()) return nullptr;
    auto it = m_windows.constFind(id);
    if (it == m_windows.constEnd() || !it.value().visible) return nullptr;
    return &it.value();
}

double SnowEngine::floorYAt(double worldX) const {
    QRectF screenRect = m_bounds;
    for (const QRectF &sr : m_screenRects) {
        if (worldX >= sr.left() && worldX <= sr.right()) {
            screenRect = sr;
            break;
        }
    }
    double bestY = screenRect.bottom();
    for (auto it = m_docks.constBegin(); it != m_docks.constEnd(); ++it) {
        const QRectF &d = it.value();
        if (worldX >= d.left() && worldX <= d.right() &&
            d.top() > screenRect.top() + screenRect.height() * 0.65 &&
            d.bottom() >= screenRect.bottom() - 12.0) {
            bestY = std::min(bestY, d.top());
        }
    }
    return bestY;
}

bool SnowEngine::hasActiveMotion() const {
    if (m_enabled || !m_flakes.empty() || !m_particles.empty() || m_roll.active || !m_dragSnowmanId.isEmpty()) {
        return true;
    }
    for (const Snowman &sm : m_snowmen) {
        if (!sm.grounded || std::abs(sm.tiltAngle) > 0.002 || std::abs(sm.tiltVel) > 0.005) {
            return true;
        }
    }
    for (auto it = m_windows.constBegin(); it != m_windows.constEnd(); ++it) {
        const TrackedWindow &win = it.value();
        if (win.visible && (win.shakeEnergy > 0.002 || std::abs(win.sloshVel) > 0.5 ||
                            std::abs(win.shearOffset) > 0.1 || std::abs(win.liftY) > 0.1 ||
                            std::abs(win.liftVy) > 0.5 || win.wobbleTimer > 0.0 ||
                            std::abs(win.visualOffsetX) > 0.05 || std::abs(win.visualOffsetY) > 0.05)) {
            return true;
        }
    }
    return false;
}

void SnowEngine::findLandingSurface(double worldX, double startY, QString &outHostId, double &outY) const {
    outHostId.clear();
    const double floorY = floorYAt(worldX);
    outY = floorY;

    std::vector<const TrackedWindow *> frontToBack = sortedVisibleWindows();
    std::reverse(frontToBack.begin(), frontToBack.end());

    double bestY = floorY + 1.0;
    for (const TrackedWindow *win : frontToBack) {
        if (worldX < win->x + 14.0 || worldX > win->x + win->w - 14.0) continue;
        if (win->y < startY - 35.0) continue;
        if (isOccludedAt(worldX, win->y - 1.0, win->z)) continue;
        if (win->y < bestY) {
            bestY = win->y;
            outHostId = win->id;
            outY = win->y;
        }
    }
}

double SnowEngine::scoopSnowNear(double worldX, double worldY, double radius) {
    double scooped = 0.0;
    const double reachY = radius + 24.0;

    for (auto it = m_windows.begin(); it != m_windows.end(); ++it) {
        TrackedWindow &win = it.value();
        if (!win.visible || std::abs(worldY - win.y) > reachY) continue;
        if (worldX < win.x - radius || worldX > win.x + win.w + radius) continue;

        const int n = static_cast<int>(win.snowHeights.size());
        const int cIdx = static_cast<int>((worldX - win.x) / TrackedWindow::kBucketWidth);
        const int span = std::max(1, static_cast<int>(radius / TrackedWindow::kBucketWidth));
        for (int i = std::max(0, cIdx - span); i <= std::min(n - 1, cIdx + span); ++i) {
            if (win.snowHeights[i] > 0.1) {
                const double take = win.snowHeights[i] * 0.45;
                win.snowHeights[i] -= take;
                scooped += take;
            }
        }
    }

    if (m_bottomDriftEnabled && std::abs(worldY - m_bounds.bottom()) <= reachY) {
        const int n = static_cast<int>(m_bottomDrift.size());
        const int cIdx = static_cast<int>((worldX - m_bounds.left()) / TrackedWindow::kBucketWidth);
        const int span = std::max(1, static_cast<int>(radius / TrackedWindow::kBucketWidth));
        for (int i = std::max(0, cIdx - span); i <= std::min(n - 1, cIdx + span); ++i) {
            if (m_bottomDrift[i] > 0.1) {
                const double take = m_bottomDrift[i] * 0.45;
                m_bottomDrift[i] -= take;
                scooped += take;
            }
        }
    }
    return scooped;
}

void SnowEngine::beginSnowmanBuild() {
    m_roll = SnowballRollPreview{};
    m_roll.active = true;
    m_roll.stage = 0;
    m_roll.radius = 20.0;
    emit stateChanged();
}

void SnowEngine::cancelSnowmanBuild() {
    if (!m_roll.active) return;
    // Remove incomplete snowman if canceled mid-way
    if (!m_roll.targetSnowmanId.isEmpty()) {
        for (size_t i = 0; i < m_snowmen.size(); ++i) {
            if (m_snowmen[i].id == m_roll.targetSnowmanId && m_snowmen[i].stage < 3) {
                shatterSnowman(m_snowmen[i], 0.0, 0.0);
                m_snowmen.erase(m_snowmen.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
    }
    m_roll = SnowballRollPreview{};
    emit stateChanged();
}

void SnowEngine::beginRollBall(double worldX, double worldY) {
    if (!m_roll.active) return;
    m_roll.dragging = true;
    m_roll.x = worldX;
    m_roll.y = worldY;
    m_roll.rollAngle = 0.0;

    if (m_roll.stage == 0) m_roll.radius = 18.0;
    else if (m_roll.stage == 1) m_roll.radius = 13.0;
    else m_roll.radius = 9.5;
}

void SnowEngine::moveRollBall(double worldX, double worldY) {
    if (!m_roll.active) return;
    if (!m_roll.dragging) {
        m_roll.x = worldX;
        m_roll.y = worldY;
        return;
    }

    const double dx = worldX - m_roll.x;
    const double dy = worldY - m_roll.y;
    const double dist = std::hypot(dx, dy);

    m_roll.x = worldX;
    m_roll.y = worldY;
    m_roll.rollAngle += dx / std::max(8.0, m_roll.radius);

    double maxR = 34.0;
    if (m_roll.stage == 1) {
        maxR = 25.0;
        for (const Snowman &sm : m_snowmen) {
            if (sm.id == m_roll.targetSnowmanId) {
                maxR = std::min(25.0, sm.rBase * 0.84);
                break;
            }
        }
    } else if (m_roll.stage == 2) {
        maxR = 18.0;
        for (const Snowman &sm : m_snowmen) {
            if (sm.id == m_roll.targetSnowmanId) {
                maxR = std::min(18.0, sm.rMid * 0.82);
                break;
            }
        }
    }

    const double scooped = scoopSnowNear(worldX, worldY, m_roll.radius);
    const double growth = dist * 0.055 + scooped * 0.14;
    m_roll.radius = std::min(maxR, m_roll.radius + growth);

    if (dist > 6.0 && static_cast<int>(m_particles.size()) < kMaxParticles && randRange(0.0, 1.0) < 0.45) {
        DislodgedParticle p;
        p.kind = ParticleKind::Powder;
        p.x = worldX + randRange(-m_roll.radius * 0.5, m_roll.radius * 0.5);
        p.y = worldY + m_roll.radius * 0.65;
        p.prevY = p.y;
        p.vx = -dx * 2.5 + randRange(-35.0, 35.0);
        p.vy = -randRange(10.0, 45.0);
        p.radius = randRange(2.0, 3.6);
        p.alpha = randRange(0.45, 0.72);
        p.drag = 4.2;
        p.gravityScale = 0.35;
        p.maxLife = randRange(0.9, 1.8);
        m_particles.push_back(p);
    }
}

bool SnowEngine::endRollBall(double worldX, double worldY) {
    if (!m_roll.active) return false;
    m_roll.dragging = false;
    m_roll.x = worldX;
    m_roll.y = worldY;

    if (m_roll.stage == 0) {
        Snowman sm;
        sm.id = QStringLiteral("snowman-%1").arg(m_nextSnowmanSeq++);
        sm.stage = 1;
        sm.rBase = std::clamp(m_roll.radius, 18.0, 34.0);
        sm.rMid = sm.rBase * 0.73;
        sm.rHead = sm.rBase * 0.50;
        sm.scarfColorIndex = randInt(0, 4);
        sm.hatStyle = randInt(0, 2);
        sm.swayPhase = randRange(0.0, 6.28318);

        QString hostId;
        double surfaceY = m_bounds.bottom();
        findLandingSurface(worldX, worldY, hostId, surfaceY);

        sm.hostWindowId = hostId;
        if (const TrackedWindow *win = findWindowById(hostId)) {
            sm.relX = std::clamp(worldX - win->x, sm.rBase + 4.0, std::max(sm.rBase + 4.0, win->w - sm.rBase - 4.0));
            sm.x = win->x + sm.relX;
        } else {
            sm.relX = std::clamp(worldX, m_bounds.left() + sm.rBase, m_bounds.right() - sm.rBase);
            sm.x = sm.relX;
        }
        sm.y = std::min(worldY + sm.rBase, surfaceY);
        sm.grounded = (sm.y >= surfaceY - 1.5);
        if (sm.grounded) {
            sm.y = surfaceY;
        }

        m_snowmen.push_back(sm);
        m_roll.stage = 1;
        m_roll.targetSnowmanId = sm.id;
        m_roll.radius = sm.rMid * 0.75;
        emit stateChanged();
        return false;
    }

    Snowman *target = nullptr;
    for (Snowman &sm : m_snowmen) {
        if (sm.id == m_roll.targetSnowmanId) {
            target = &sm;
            break;
        }
    }
    if (!target) {
        m_roll = SnowballRollPreview{};
        emit snowmanBuildFinished();
        emit stateChanged();
        return true;
    }

    if (m_roll.stage == 1) {
        target->rMid = std::clamp(m_roll.radius, 12.0, std::min(25.0, target->rBase * 0.84));
        target->stage = 2;
        target->tiltVel += randRange(-1.8, 1.8);
        const double seamY = target->y - target->rBase * 1.75;
        for (int k = 0; k < 10 && static_cast<int>(m_particles.size()) < kMaxParticles; ++k) {
            DislodgedParticle p;
            p.kind = ParticleKind::Powder;
            p.x = target->x + randRange(-target->rMid, target->rMid);
            p.y = seamY + randRange(-4.0, 4.0);
            p.prevY = p.y;
            p.vx = randRange(-70.0, 70.0);
            p.vy = -randRange(15.0, 65.0);
            p.radius = randRange(2.0, 3.6);
            p.alpha = 0.7;
            p.drag = 4.0;
            p.gravityScale = 0.4;
            p.maxLife = 1.4;
            m_particles.push_back(p);
        }
        m_roll.stage = 2;
        m_roll.radius = target->rMid * 0.65;
        emit stateChanged();
        return false;
    }

    // Stage 2 -> finish head & accessories!
    target->rHead = std::clamp(m_roll.radius, 9.0, std::min(18.0, target->rMid * 0.82));
    target->stage = 3;
    target->tiltVel += randRange(-2.5, 2.5);

    const double topY = target->y - target->rBase * 1.65 - target->rMid * 1.60 - target->rHead;
    for (int k = 0; k < 24 && static_cast<int>(m_particles.size()) < kMaxParticles; ++k) {
        DislodgedParticle p;
        p.kind = (k % 3 == 0) ? ParticleKind::Powder : ParticleKind::Flake;
        p.x = target->x + randRange(-target->rBase, target->rBase);
        p.y = topY + randRange(-14.0, 26.0);
        p.prevY = p.y;
        p.vx = randRange(-120.0, 120.0);
        p.vy = -randRange(35.0, 140.0);
        p.radius = randRange(2.2, 4.4);
        p.alpha = 0.92;
        p.drag = 2.4;
        p.gravityScale = 0.65;
        p.maxLife = randRange(1.8, 3.4);
        m_particles.push_back(p);
    }

    m_roll = SnowballRollPreview{};
    emit snowmanBuildFinished();
    emit stateChanged();
    return true;
}

void SnowEngine::clearSnowmen(bool shatter) {
    if (m_snowmen.empty()) return;
    if (shatter) {
        for (const Snowman &sm : m_snowmen) {
            shatterSnowman(sm, 0.0, 0.0);
        }
    }
    m_snowmen.clear();
    if (m_roll.active) {
        m_roll = SnowballRollPreview{};
        emit snowmanBuildFinished();
    }
    emit stateChanged();
}

void SnowEngine::shatterSnowman(const Snowman &sm, double impulseVx, double impulseVy) {
    const double baseCy = sm.y - sm.rBase;
    const double midCy = sm.y - sm.rBase * 1.68 - sm.rMid * 0.72;
    const double headCy = midCy - sm.rMid * 0.82 - sm.rHead * 0.85;

    auto spawnBurstAt = [&](double cx, double cy, double r, int clumps, int flakes) {
        for (int k = 0; k < clumps && static_cast<int>(m_particles.size()) < kMaxParticles; ++k) {
            DislodgedParticle p;
            p.kind = ParticleKind::Clump;
            p.x = cx + randRange(-r * 0.6, r * 0.6);
            p.y = cy + randRange(-r * 0.6, r * 0.6);
            p.prevY = p.y;
            p.vx = impulseVx * 0.4 + randRange(-140.0, 140.0);
            p.vy = impulseVy * 0.2 - randRange(40.0, 150.0);
            p.radius = randRange(3.6, 7.6);
            p.rotation = randRange(0.0, 6.28318);
            p.rotSpeed = randRange(-8.0, 8.0);
            p.drag = 0.9;
            p.gravityScale = 1.1;
            p.shapeSeed = randInt(0, 10000);
            p.maxLife = randRange(3.5, 6.5);
            p.ignoreWindowId = sm.hostWindowId;
            p.ignoreTimer = 0.45;
            m_particles.push_back(p);
        }
        for (int k = 0; k < flakes && static_cast<int>(m_particles.size()) < kMaxParticles; ++k) {
            DislodgedParticle p;
            p.kind = (k % 2 == 0) ? ParticleKind::Flake : ParticleKind::Powder;
            p.x = cx + randRange(-r, r);
            p.y = cy + randRange(-r, r);
            p.prevY = p.y;
            p.vx = impulseVx * 0.3 + randRange(-160.0, 160.0);
            p.vy = -randRange(20.0, 130.0);
            p.radius = randRange(2.2, 4.2);
            p.alpha = 0.88;
            p.drag = (p.kind == ParticleKind::Powder) ? 4.0 : 2.0;
            p.gravityScale = (p.kind == ParticleKind::Powder) ? 0.4 : 0.8;
            p.maxLife = randRange(1.8, 4.0);
            p.ignoreWindowId = sm.hostWindowId;
            p.ignoreTimer = 0.45;
            m_particles.push_back(p);
        }
    };

    spawnBurstAt(sm.x, baseCy, sm.rBase, 8, 12);
    if (sm.stage >= 2) spawnBurstAt(sm.x, midCy, sm.rMid, 6, 10);
    if (sm.stage >= 3) spawnBurstAt(sm.x, headCy, sm.rHead, 4, 8);
}

void SnowEngine::updateSnowmen(double dt) {
    for (size_t i = 0; i < m_snowmen.size();) {
        Snowman &sm = m_snowmen[i];
        bool shattered = false;

        if (!sm.hostWindowId.isEmpty()) {
            const TrackedWindow *host = findWindowById(sm.hostWindowId);
            if (!host) {
                // Host window was minimized, hidden, or closed: detach and fall
                sm.hostWindowId.clear();
                sm.grounded = false;
                sm.vy = 0.0;
            } else {
                const double clampedRel = std::clamp(sm.relX, sm.rBase + 4.0, std::max(sm.rBase + 4.0, host->w - sm.rBase - 4.0));
                sm.relX = clampedRel;
                sm.x = host->x + host->visualOffsetX + clampedRel;

                if (sm.grounded) {
                    sm.y = host->y + host->visualOffsetY;
                }

                // Wobble & damage when shaking host window
                if (std::abs(host->smoothVx) > 20.0 || host->shakeEnergy > 0.1) {
                    sm.tiltVel += (-host->smoothVx * 0.0045) * dt * 15.0;
                }
                if (host->shakeEnergy > 0.85) {
                    sm.damage += (host->shakeEnergy - 0.75) * 1.45 * dt;
                    if (randRange(0.0, 1.0) < 0.35 && static_cast<int>(m_particles.size()) < kMaxParticles) {
                        DislodgedParticle p;
                        p.kind = ParticleKind::Powder;
                        p.x = sm.x + randRange(-sm.rBase, sm.rBase);
                        p.y = sm.y - randRange(sm.rBase * 0.5, sm.totalHeight() * 0.85);
                        p.prevY = p.y;
                        p.vx = -host->smoothVx * 0.25 + randRange(-70.0, 70.0);
                        p.vy = -randRange(10.0, 60.0);
                        p.radius = randRange(2.2, 3.8);
                        p.alpha = 0.72;
                        p.drag = 4.0;
                        p.gravityScale = 0.4;
                        p.maxLife = 1.6;
                        m_particles.push_back(p);
                    }
                } else {
                    sm.damage = std::max(0.0, sm.damage - dt * 0.5);
                }

                if (sm.damage >= 1.0) {
                    shatterSnowman(sm, host->smoothVx, host->smoothVy);
                    shattered = true;
                }
            }
        }

        if (!shattered && sm.hostWindowId.isEmpty() && sm.grounded && !sm.beingDragged) {
            sm.y = floorYAt(sm.x);
        }

        if (!shattered && !sm.grounded && !sm.beingDragged) {
            const double prevY = sm.y;
            sm.vy += kGravity * dt;
            sm.y += sm.vy * dt;

            QString landHost;
            double landY = m_bounds.bottom();
            findLandingSurface(sm.x, prevY, landHost, landY);
            if (sm.y >= landY) {
                sm.y = landY;
                sm.grounded = true;
                sm.hostWindowId = landHost;
                if (const TrackedWindow *win = findWindowById(landHost)) {
                    sm.relX = sm.x - win->x;
                } else {
                    sm.relX = sm.x;
                }

                // Soft snow puff on landing
                for (int k = 0; k < 8 && static_cast<int>(m_particles.size()) < kMaxParticles; ++k) {
                    DislodgedParticle p;
                    p.kind = ParticleKind::Powder;
                    p.x = sm.x + randRange(-sm.rBase, sm.rBase);
                    p.y = sm.y - 2.0;
                    p.prevY = p.y;
                    p.vx = randRange(-85.0, 85.0);
                    p.vy = -randRange(15.0, 55.0);
                    p.radius = randRange(2.2, 3.6);
                    p.alpha = 0.75;
                    p.drag = 4.2;
                    p.gravityScale = 0.35;
                    p.maxLife = 1.4;
                    m_particles.push_back(p);
                }
                sm.vy = 0.0;
            }
        }

        if (!shattered) {
            // Damped harmonic spring for cute snowman wobble
            const double springAcc = -42.0 * sm.tiltAngle - 6.5 * sm.tiltVel;
            sm.tiltVel += springAcc * dt;
            sm.tiltAngle = std::clamp(sm.tiltAngle + sm.tiltVel * dt, -0.45, 0.45);
            ++i;
        } else {
            if (m_roll.active && m_roll.targetSnowmanId == sm.id) {
                m_roll = SnowballRollPreview{};
                emit snowmanBuildFinished();
            }
            m_snowmen.erase(m_snowmen.begin() + static_cast<std::ptrdiff_t>(i));
            emit stateChanged();
        }
    }
}

QString SnowEngine::hitTestSnowman(double worldX, double worldY) const {
    for (int i = static_cast<int>(m_snowmen.size()) - 1; i >= 0; --i) {
        const Snowman &sm = m_snowmen[i];
        if (!sm.boundingRect().contains(worldX, worldY)) continue;

        if (!sm.hostWindowId.isEmpty()) {
            if (const TrackedWindow *host = findWindowById(sm.hostWindowId)) {
                if (isOccludedAt(worldX, worldY, host->z)) continue;
            }
        }
        return sm.id;
    }
    return QString();
}

bool SnowEngine::beginDragSnowman(double worldX, double worldY) {
    if (m_roll.active) return false;
    const QString hitId = hitTestSnowman(worldX, worldY);
    if (hitId.isEmpty()) return false;

    for (Snowman &sm : m_snowmen) {
        if (sm.id == hitId) {
            sm.beingDragged = true;
            sm.hostWindowId.clear();
            sm.grounded = false;
            sm.vy = 0.0;
            sm.damage = 0.0;
            m_dragSnowmanId = sm.id;
            m_dragOffsetX = sm.x - worldX;
            m_dragOffsetY = sm.y - worldY;
            m_dragPrevX = worldX;
            return true;
        }
    }
    return false;
}

void SnowEngine::moveDragSnowman(double worldX, double worldY) {
    if (m_dragSnowmanId.isEmpty()) return;
    for (Snowman &sm : m_snowmen) {
        if (sm.id == m_dragSnowmanId) {
            const double dx = worldX - m_dragPrevX;
            m_dragPrevX = worldX;

            sm.x = std::clamp(worldX + m_dragOffsetX, m_bounds.left() + sm.rBase, m_bounds.right() - sm.rBase);
            sm.y = std::clamp(worldY + m_dragOffsetY, m_bounds.top() + sm.totalHeight(), floorYAt(sm.x));
            sm.tiltVel = std::clamp(sm.tiltVel - dx * 0.09, -4.5, 4.5);

            if (std::abs(dx) > 8.0 && static_cast<int>(m_particles.size()) < kMaxParticles && randRange(0.0, 1.0) < 0.35) {
                DislodgedParticle p;
                p.kind = ParticleKind::Powder;
                p.x = sm.x + randRange(-sm.rBase * 0.6, sm.rBase * 0.6);
                p.y = sm.y - randRange(4.0, sm.totalHeight() * 0.7);
                p.prevY = p.y;
                p.vx = -dx * 1.5 + randRange(-40.0, 40.0);
                p.vy = randRange(-20.0, 30.0);
                p.radius = randRange(2.0, 3.4);
                p.alpha = 0.65;
                p.drag = 4.0;
                p.gravityScale = 0.4;
                p.maxLife = 1.2;
                m_particles.push_back(p);
            }
            return;
        }
    }
}

void SnowEngine::endDragSnowman(double worldX, double worldY) {
    if (m_dragSnowmanId.isEmpty()) return;
    for (Snowman &sm : m_snowmen) {
        if (sm.id == m_dragSnowmanId) {
            sm.x = std::clamp(worldX + m_dragOffsetX, m_bounds.left() + sm.rBase, m_bounds.right() - sm.rBase);
            sm.y = std::clamp(worldY + m_dragOffsetY, m_bounds.top() + sm.totalHeight(), floorYAt(sm.x));
            sm.beingDragged = false;
            sm.grounded = false;
            sm.vy = 0.0;

            // Snap gently if dropped right onto or slightly below a window's top edge
            QString landHost;
            double landY = m_bounds.bottom();
            findLandingSurface(sm.x, sm.y - sm.rBase * 0.9, landHost, landY);
            if (std::abs(sm.y - landY) <= sm.rBase * 1.1) {
                sm.y = landY;
                sm.grounded = true;
                sm.hostWindowId = landHost;
                if (const TrackedWindow *win = findWindowById(landHost)) {
                    sm.relX = sm.x - win->x;
                } else {
                    sm.relX = sm.x;
                }
            }
            break;
        }
    }
    m_dragSnowmanId.clear();
}

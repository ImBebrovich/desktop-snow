#include "SnowOverlayWindow.h"
#include "SnowEngine.h"

#include <LayerShellQt/Window>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QShowEvent>
#include <QWindow>
#include <qpa/qplatformnativeinterface.h>
#include <wayland-client.h>

#include <algorithm>
#include <cmath>

SnowOverlayWindow::SnowOverlayWindow(SnowEngine *engine, QScreen *screen, QWidget *parent)
    : QWidget(parent)
    , m_engine(engine)
    , m_screen(screen) {
    setWindowTitle(QStringLiteral("Desktop Snow"));
    setWindowFlags(
        Qt::FramelessWindowHint |
        Qt::WindowTransparentForInput |
        Qt::WindowDoesNotAcceptFocus |
        Qt::Tool
    );
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFocusPolicy(Qt::NoFocus);

    if (m_screen) {
        setGeometry(m_screen->geometry());
    }
    initSprites();
    configureLayerShell();
}

void SnowOverlayWindow::configureLayerShell() {
    if (m_layerConfigured) return;
    winId();
    QWindow *win = windowHandle();
    if (!win) return;

    if (m_screen) {
        win->setScreen(m_screen);
    }

    auto *layerWin = LayerShellQt::Window::get(win);
    if (layerWin) {
        layerWin->setLayer(LayerShellQt::Window::LayerTop);
        const LayerShellQt::Window::Anchors anchors =
            LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop) |
            LayerShellQt::Window::AnchorBottom |
            LayerShellQt::Window::AnchorLeft |
            LayerShellQt::Window::AnchorRight;
        layerWin->setAnchors(anchors);
        layerWin->setExclusiveZone(-1);
        layerWin->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        layerWin->setActivateOnShow(false);
        layerWin->setScope(QStringLiteral("desktop-snow"));
        if (m_screen) {
            layerWin->setScreen(m_screen);
        }
        m_layerConfigured = true;
    }
}

void SnowOverlayWindow::applyEmptyInputRegion() {
    QWindow *win = windowHandle();
    if (!win) return;

    auto *wlApp = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    auto *pni = QGuiApplication::platformNativeInterface();
    if (!wlApp || !pni) return;

    auto *compositor = wlApp->compositor();
    auto *surface = static_cast<wl_surface *>(pni->nativeResourceForWindow("surface", win));
    if (compositor && surface) {
        wl_region *emptyRegion = wl_compositor_create_region(compositor);
        wl_surface_set_input_region(surface, emptyRegion);
        wl_region_destroy(emptyRegion);
    }
}

void SnowOverlayWindow::showEvent(QShowEvent *event) {
    configureLayerShell();
    QWidget::showEvent(event);
    applyEmptyInputRegion();
}

void SnowOverlayWindow::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    applyEmptyInputRegion();
}

void SnowOverlayWindow::initSprites() {
    // Sprite 0: tiny soft dot
    {
        QPixmap pm(16, 16);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QRadialGradient grad(8, 8, 7.5);
        grad.setColorAt(0.0, QColor(255, 255, 255, 255));
        grad.setColorAt(0.55, QColor(245, 250, 255, 210));
        grad.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setBrush(grad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(0, 0, 16, 16);
        m_sprites[0] = pm;
    }
    // Sprite 1: medium soft flake
    {
        QPixmap pm(24, 24);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QRadialGradient grad(12, 12, 11.5);
        grad.setColorAt(0.0, QColor(255, 255, 255, 255));
        grad.setColorAt(0.42, QColor(242, 249, 255, 230));
        grad.setColorAt(0.75, QColor(225, 240, 255, 90));
        grad.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setBrush(grad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(0, 0, 24, 24);
        m_sprites[1] = pm;
    }
    // Sprite 2: larger glowing puff
    {
        QPixmap pm(32, 32);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QRadialGradient grad(16, 16, 15.5);
        grad.setColorAt(0.0, QColor(255, 255, 255, 255));
        grad.setColorAt(0.35, QColor(245, 250, 255, 235));
        grad.setColorAt(0.72, QColor(220, 238, 255, 95));
        grad.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setBrush(grad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(0, 0, 32, 32);
        m_sprites[2] = pm;
    }
    // Sprite 3: 6-point crystal snowflake with soft glow
    {
        QPixmap pm(36, 36);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);

        QRadialGradient halo(18, 18, 16.5);
        halo.setColorAt(0.0, QColor(255, 255, 255, 160));
        halo.setColorAt(0.5, QColor(235, 246, 255, 70));
        halo.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setBrush(halo);
        p.setPen(Qt::NoPen);
        p.drawEllipse(0, 0, 36, 36);

        p.translate(18, 18);
        QPen armPen(QColor(255, 255, 255, 240), 1.5, Qt::SolidLine, Qt::RoundCap);
        QPen branchPen(QColor(255, 255, 255, 210), 1.15, Qt::SolidLine, Qt::RoundCap);
        for (int i = 0; i < 6; ++i) {
            p.save();
            p.rotate(i * 60.0);
            p.setPen(armPen);
            p.drawLine(QPointF(0, 0), QPointF(0, -12.0));
            p.setPen(branchPen);
            p.drawLine(QPointF(0, -6.5), QPointF(-3.2, -9.5));
            p.drawLine(QPointF(0, -6.5), QPointF(3.2, -9.5));
            p.restore();
        }
        m_sprites[3] = pm;
    }

    // Pre-render 4 irregular multi-lobed snow clump sprites for realistic chunks
    static constexpr double kClumpLobes[4][4][3] = {
        {{0.0, -2.5, 9.5}, {-7.0, 2.5, 7.2}, {6.8, 2.0, 7.6}, {1.0, 6.0, 6.5}},
        {{-4.5, -2.0, 8.6}, {5.2, -1.5, 8.2}, {-2.0, 5.2, 7.5}, {5.0, 4.5, 6.4}},
        {{0.0, -4.0, 8.2}, {-6.5, 0.5, 8.4}, {6.5, 1.5, 7.0}, {0.5, 5.0, 8.0}},
        {{-3.0, -3.5, 9.0}, {5.8, -0.5, 7.5}, {-5.5, 4.0, 6.8}, {3.0, 5.2, 7.4}}
    };
    for (int v = 0; v < 4; ++v) {
        QPixmap pm(40, 40);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(20, 20);

        // Soft icy shadow underside
        p.setPen(Qt::NoPen);
        for (int l = 0; l < 4; ++l) {
            const double lx = kClumpLobes[v][l][0];
            const double ly = kClumpLobes[v][l][1] + 1.8;
            const double lr = kClumpLobes[v][l][2];
            QRadialGradient shade(lx, ly, lr);
            shade.setColorAt(0.0, QColor(208, 228, 248, 220));
            shade.setColorAt(0.75, QColor(215, 234, 252, 160));
            shade.setColorAt(1.0, QColor(220, 238, 255, 0));
            p.setBrush(shade);
            p.drawEllipse(QPointF(lx, ly), lr, lr);
        }
        // Bright snowy body
        for (int l = 0; l < 4; ++l) {
            const double lx = kClumpLobes[v][l][0];
            const double ly = kClumpLobes[v][l][1];
            const double lr = kClumpLobes[v][l][2];
            QRadialGradient snow(lx - 1.5, ly - 2.0, lr);
            snow.setColorAt(0.0, QColor(255, 255, 255, 255));
            snow.setColorAt(0.65, QColor(246, 251, 255, 235));
            snow.setColorAt(1.0, QColor(235, 245, 255, 0));
            p.setBrush(snow);
            p.drawEllipse(QPointF(lx, ly), lr, lr);
        }
        m_clumpSprites[v] = pm;
    }
}

void SnowOverlayWindow::drawSnowdrift(QPainter &p, const std::vector<double> &heights,
                                      double originX, double baseY, double totalWidth,
                                      double shearOffset) const {
    const int n = static_cast<int>(heights.size());
    if (n < 2) return;

    double maxH = 0.0;
    for (double h : heights) {
        if (h > maxH) maxH = h;
    }
    if (maxH < 0.35) return;

    const double bucketW = totalWidth / n;
    const double bottomOverlapY = baseY + 1.5;

    // Collect top points
    std::vector<QPointF> pts;
    pts.reserve(n + 2);
    pts.emplace_back(originX + 1.0, bottomOverlapY);
    for (int i = 0; i < n; ++i) {
        const double h = heights[i];
        const double px = originX + (i + 0.5) * bucketW + shearOffset * (h / TrackedWindow::kMaxSnowHeight);
        const double py = baseY - h;
        pts.emplace_back(px, py);
    }
    pts.emplace_back(originX + totalWidth - 1.0, bottomOverlapY);

    QPainterPath contour;
    contour.moveTo(pts.front());
    for (size_t i = 1; i + 1 < pts.size(); ++i) {
        const QPointF mid = (pts[i] + pts[i + 1]) * 0.5;
        contour.quadTo(pts[i], mid);
    }
    contour.lineTo(pts.back());

    QPainterPath fillPath = contour;
    fillPath.lineTo(originX + totalWidth - 1.0, bottomOverlapY);
    fillPath.lineTo(originX + 1.0, bottomOverlapY);
    fillPath.closeSubpath();

    QLinearGradient grad(0.0, baseY - maxH, 0.0, bottomOverlapY);
    grad.setColorAt(0.0, QColor(255, 255, 255, 248));
    grad.setColorAt(0.65, QColor(242, 248, 255, 240));
    grad.setColorAt(1.0, QColor(215, 232, 250, 225));

    p.setPen(Qt::NoPen);
    p.setBrush(grad);
    p.drawPath(fillPath);

    // Subtle crisp icy highlight along the crest
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 245), 1.1));
    p.drawPath(contour);
}

void SnowOverlayWindow::paintEvent(QPaintEvent *) {
    if (!m_engine) return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRect screenGeo = m_screen ? m_screen->geometry() : rect();
    const QPoint origin = screenGeo.topLeft();

    // 1. Draw snowdrifts accumulated on top edges of visible windows (clipped against higher-Z windows)
    const auto visibleWindows = m_engine->sortedVisibleWindows();
    for (const TrackedWindow *win : visibleWindows) {
        if (win->maxSnow() < 0.35) continue;

        const QRect driftBounds(
            static_cast<int>(std::floor(win->x - 16)),
            static_cast<int>(std::floor(win->y + win->liftY - TrackedWindow::kMaxSnowHeight - 8)),
            static_cast<int>(std::ceil(win->w + 32)),
            static_cast<int>(std::ceil(TrackedWindow::kMaxSnowHeight + 24))
        );
        if (!driftBounds.intersects(screenGeo)) continue;

        p.save();
        const QRegion clipRegion = m_engine->visibleClipForWindow(win, screenGeo).translated(-origin);
        p.setClipRegion(clipRegion);
        p.translate(-origin);
        drawSnowdrift(p, win->snowHeights, win->x, win->y + win->liftY, win->w, win->shearOffset);
        p.restore();
    }

    // 2. Optional bottom-of-screen snowdrift
    if (m_engine->bottomDriftEnabled() && !m_engine->bottomDrift().empty()) {
        const QRectF vb = m_engine->virtualBounds();
        p.save();
        p.translate(-origin);
        drawSnowdrift(p, m_engine->bottomDrift(), vb.left(), screenGeo.bottom() + 1,
                      vb.width(), 0.0);
        p.restore();
    }

    // 3. Draw falling snowflakes
    p.save();
    p.translate(-origin);
    const auto &flakes = m_engine->snowflakes();
    for (const Snowflake &f : flakes) {
        const double d = f.radius * 2.6;
        if (f.x + d < screenGeo.left() || f.x - d > screenGeo.right() ||
            f.y + d < screenGeo.top() || f.y - d > screenGeo.bottom()) {
            continue;
        }
        p.setOpacity(f.alpha);
        const QPixmap &sprite = m_sprites[std::clamp(f.spriteIndex, 0, 3)];
        p.drawPixmap(QRectF(f.x - d * 0.5, f.y - d * 0.5, d, d), sprite, QRectF(sprite.rect()));
    }

    // 4. Draw shaken-off snow particles (clumps, flakes, powder mist)
    const auto &particles = m_engine->particles();
    for (const DislodgedParticle &pt : particles) {
        const double d = pt.radius * 2.8;
        if (pt.x + d < screenGeo.left() || pt.x - d > screenGeo.right() ||
            pt.y + d < screenGeo.top() || pt.y - d > screenGeo.bottom()) {
            continue;
        }
        const double fadeWindow = (pt.kind == ParticleKind::Powder) ? 0.65 : 0.8;
        const double fade = std::clamp(1.0 - std::max(0.0, pt.life - (pt.maxLife - fadeWindow)) / fadeWindow, 0.0, 1.0);
        p.setOpacity(pt.alpha * fade);

        if (pt.kind == ParticleKind::Clump) {
            const QPixmap &clump = m_clumpSprites[pt.shapeSeed & 3];
            p.save();
            p.translate(pt.x, pt.y);
            p.rotate(pt.rotation * 57.2957795);
            p.drawPixmap(QRectF(-d * 0.5, -d * 0.5, d, d), clump, QRectF(clump.rect()));
            p.restore();
        } else if (pt.kind == ParticleKind::Powder) {
            const QPixmap &sprite = m_sprites[1];
            const double speed = std::hypot(pt.vx, pt.vy);
            if (speed > 60.0) {
                const double angle = std::atan2(pt.vy, pt.vx) * 57.2957795;
                const double stretch = std::clamp(1.0 + speed / 260.0, 1.0, 1.85);
                p.save();
                p.translate(pt.x, pt.y);
                p.rotate(angle);
                p.scale(stretch, 0.85);
                p.drawPixmap(QRectF(-d * 0.5, -d * 0.5, d, d), sprite, QRectF(sprite.rect()));
                p.restore();
            } else {
                p.drawPixmap(QRectF(pt.x - d * 0.5, pt.y - d * 0.5, d, d), sprite, QRectF(sprite.rect()));
            }
        } else {
            const QPixmap &sprite = m_sprites[pt.radius > 3.2 ? 2 : 1];
            p.drawPixmap(QRectF(pt.x - d * 0.5, pt.y - d * 0.5, d, d), sprite, QRectF(sprite.rect()));
        }
    }
    p.restore();
}

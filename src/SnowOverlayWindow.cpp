#include "SnowOverlayWindow.h"
#include "SnowEngine.h"

#include <LayerShellQt/Window>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QMouseEvent>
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
        Qt::WindowDoesNotAcceptFocus |
        Qt::Tool
    );
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setMouseTracking(true);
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

QRegion SnowOverlayWindow::computeDesiredInputRegion() const {
    if (m_dragging) {
        return QRegion(rect());
    }
    if (!m_engine || m_engine->isBuildingSnowman() || m_engine->snowmen().empty()) {
        return QRegion();
    }

    const QRect screenGeo = m_screen ? m_screen->geometry() : rect();
    const QPoint origin = screenGeo.topLeft();

    QRegion result;
    for (const Snowman &sm : m_engine->snowmen()) {
        const QRect localBox = sm.boundingRect().toAlignedRect().translated(-origin).intersected(rect());
        if (localBox.isEmpty()) continue;

        if (!sm.hostWindowId.isEmpty()) {
            if (const TrackedWindow *host = m_engine->findWindowById(sm.hostWindowId)) {
                result |= QRegion(localBox).intersected(m_engine->visibleClipForWindow(host, screenGeo).translated(-origin));
            }
        } else {
            result |= QRegion(localBox);
        }
    }
    return result;
}

void SnowOverlayWindow::applyInputRegion(const QRegion &region) {
    QWindow *win = windowHandle();
    if (!win) return;

    auto *wlApp = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    auto *pni = QGuiApplication::platformNativeInterface();
    if (!wlApp || !pni) return;

    auto *compositor = wlApp->compositor();
    auto *surface = static_cast<wl_surface *>(pni->nativeResourceForWindow("surface", win));
    if (compositor && surface) {
        wl_region *wlReg = wl_compositor_create_region(compositor);
        for (const QRect &r : region) {
            if (!r.isEmpty()) {
                wl_region_add(wlReg, r.x(), r.y(), r.width(), r.height());
            }
        }
        wl_surface_set_input_region(surface, wlReg);
        wl_region_destroy(wlReg);
        wl_surface_commit(surface);
    }
}

void SnowOverlayWindow::syncInputRegion(bool force) {
    const QRegion desired = computeDesiredInputRegion();
    if (!force && m_hasAppliedInputRegion && desired == m_lastInputRegion) {
        return;
    }
    applyInputRegion(desired);
    m_lastInputRegion = desired;
    m_hasAppliedInputRegion = true;
}

void SnowOverlayWindow::showEvent(QShowEvent *event) {
    configureLayerShell();
    QWidget::showEvent(event);
    syncInputRegion(true);
}

void SnowOverlayWindow::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    syncInputRegion(true);
}

void SnowOverlayWindow::mousePressEvent(QMouseEvent *event) {
    if (!m_engine || event->button() != Qt::LeftButton) return;
    const QPointF g = event->globalPosition();
    if (m_engine->beginDragSnowman(g.x(), g.y())) {
        m_dragging = true;
        setCursor(Qt::ClosedHandCursor);
        syncInputRegion(true);
        update();
    }
}

void SnowOverlayWindow::mouseMoveEvent(QMouseEvent *event) {
    if (!m_engine) return;
    const QPointF g = event->globalPosition();
    if (m_dragging) {
        m_engine->moveDragSnowman(g.x(), g.y());
        update();
    } else {
        const bool overSnowman = !m_engine->hitTestSnowman(g.x(), g.y()).isEmpty();
        setCursor(overSnowman ? Qt::OpenHandCursor : Qt::ArrowCursor);
    }
}

void SnowOverlayWindow::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_engine || !m_dragging || event->button() != Qt::LeftButton) return;
    const QPointF g = event->globalPosition();
    m_engine->endDragSnowman(g.x(), g.y());
    m_dragging = false;
    const bool overSnowman = !m_engine->hitTestSnowman(g.x(), g.y()).isEmpty();
    setCursor(overSnowman ? Qt::OpenHandCursor : Qt::ArrowCursor);
    syncInputRegion(true);
    update();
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
    // Sprite 3: foreground out-of-focus bokeh flake
    {
        QPixmap pm(48, 48);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QRadialGradient grad(24, 24, 23.0);
        grad.setColorAt(0.0, QColor(255, 255, 255, 210));
        grad.setColorAt(0.38, QColor(244, 250, 255, 165));
        grad.setColorAt(0.70, QColor(225, 242, 255, 65));
        grad.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setBrush(grad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(0, 0, 48, 48);
        m_sprites[3] = pm;
    }
    // Sprites 4..7: 4 distinct intricate 6-point crystal snowflakes
    for (int v = 0; v < 4; ++v) {
        QPixmap pm(44, 44);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);

        QRadialGradient halo(22, 22, 20.0);
        halo.setColorAt(0.0, QColor(255, 255, 255, 130));
        halo.setColorAt(0.45, QColor(232, 245, 255, 50));
        halo.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.setBrush(halo);
        p.setPen(Qt::NoPen);
        p.drawEllipse(0, 0, 44, 44);

        p.translate(22, 22);
        QPen armPen(QColor(255, 255, 255, 242), 1.45, Qt::SolidLine, Qt::RoundCap);
        QPen branchPen(QColor(246, 252, 255, 215), 1.05, Qt::SolidLine, Qt::RoundCap);

        // Optional tiny hexagonal center plate on variants 1 & 3
        if (v == 1 || v == 3) {
            p.setPen(QPen(QColor(255, 255, 255, 220), 1.0));
            p.setBrush(QColor(245, 252, 255, 110));
            QPainterPath hex;
            for (int i = 0; i < 6; ++i) {
                const double a = i * 1.04719755;
                const QPointF pt(std::cos(a) * 3.8, std::sin(a) * 3.8);
                if (i == 0) hex.moveTo(pt);
                else hex.lineTo(pt);
            }
            hex.closeSubpath();
            p.drawPath(hex);
        }

        for (int i = 0; i < 6; ++i) {
            p.save();
            p.rotate(i * 60.0);
            p.setPen(armPen);
            const double len = (v == 2) ? 14.5 : 15.5;
            p.drawLine(QPointF(0, 0), QPointF(0, -len));
            p.setPen(branchPen);
            if (v == 0) {
                // Classic dendrite with double chevrons
                p.drawLine(QPointF(0, -6.5), QPointF(-3.8, -9.8));
                p.drawLine(QPointF(0, -6.5), QPointF(3.8, -9.8));
                p.drawLine(QPointF(0, -10.8), QPointF(-3.0, -13.6));
                p.drawLine(QPointF(0, -10.8), QPointF(3.0, -13.6));
            } else if (v == 1) {
                // Stellar plate with wide lower wings & tip diamond
                p.drawLine(QPointF(0, -7.5), QPointF(-4.6, -10.8));
                p.drawLine(QPointF(0, -7.5), QPointF(4.6, -10.8));
                p.drawLine(QPointF(0, -12.0), QPointF(-2.2, -14.2));
                p.drawLine(QPointF(0, -12.0), QPointF(2.2, -14.2));
            } else if (v == 2) {
                // Delicate fern crystal
                p.drawLine(QPointF(0, -5.0), QPointF(-3.2, -7.5));
                p.drawLine(QPointF(0, -5.0), QPointF(3.2, -7.5));
                p.drawLine(QPointF(0, -8.8), QPointF(-4.2, -11.6));
                p.drawLine(QPointF(0, -8.8), QPointF(4.2, -11.6));
                p.drawLine(QPointF(0, -12.2), QPointF(-2.2, -14.0));
                p.drawLine(QPointF(0, -12.2), QPointF(2.2, -14.0));
            } else {
                // Star with tiny crystal tips
                p.drawLine(QPointF(0, -8.5), QPointF(-4.0, -11.8));
                p.drawLine(QPointF(0, -8.5), QPointF(4.0, -11.8));
                p.drawLine(QPointF(-2.0, -13.5), QPointF(2.0, -13.5));
            }
            p.restore();
        }
        m_sprites[4 + v] = pm;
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

    // Soft ambient occlusion shadow cast onto the window top edge under the snowdrift
    if (maxH > 1.2) {
        QLinearGradient shadowGrad(0.0, baseY - 0.5, 0.0, baseY + 4.2);
        shadowGrad.setColorAt(0.0, QColor(12, 22, 42, 68));
        shadowGrad.setColorAt(1.0, QColor(12, 22, 42, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(shadowGrad);
        p.drawRect(QRectF(originX + 4.0, baseY - 0.5, std::max(0.0, totalWidth - 8.0), 4.7));
    }

    QLinearGradient grad(0.0, baseY - maxH, 0.0, bottomOverlapY);
    grad.setColorAt(0.0, QColor(255, 255, 255, 252));
    grad.setColorAt(0.45, QColor(244, 249, 255, 246));
    grad.setColorAt(0.82, QColor(222, 237, 252, 238));
    grad.setColorAt(1.0, QColor(196, 220, 244, 228));

    p.setPen(Qt::NoPen);
    p.setBrush(grad);
    p.drawPath(fillPath);

    // Subtle crisp icy highlight along the crest
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 250), 1.2));
    p.drawPath(contour);

    // Delicate twinkling ice-crystal micro-sparkles on thick sunlit drift crests
    if (maxH > 3.5 && m_engine) {
        const double t = m_engine->simTime();
        p.setPen(Qt::NoPen);
        for (int i = 2; i < n - 2; i += 6) {
            const double h = heights[i];
            if (h < 3.5) continue;
            const double glint = std::sin(t * 2.3 + i * 1.93);
            if (glint > 0.55) {
                const double sx = originX + (i + 0.5) * bucketW + shearOffset * (h / TrackedWindow::kMaxSnowHeight);
                const double sy = baseY - h * 0.72;
                const int alpha = static_cast<int>((glint - 0.55) / 0.45 * 210.0);
                p.setBrush(QColor(255, 255, 255, alpha));
                p.drawEllipse(QPointF(sx, sy), 1.15, 1.15);
            }
        }
    }
}

void SnowOverlayWindow::drawSnowman(QPainter &p, const Snowman &sm, double simTime) const {
    static const QColor kScarfColors[5] = {
        QColor(218, 52, 62),   // Festive red
        QColor(52, 138, 224),  // Winter blue
        QColor(235, 165, 42),  // Warm mustard gold
        QColor(214, 82, 152),  // Berry pink
        QColor(46, 158, 102)   // Pine green
    };
    const QColor scarfColor = kScarfColors[std::clamp(sm.scarfColorIndex, 0, 4)];
    const QColor scarfDark = scarfColor.darker(135);

    auto drawSnowBall = [&](double cx, double cy, double r) {
        // Subtle shadow at bottom edge
        QRadialGradient grad(cx - r * 0.28, cy - r * 0.30, r * 1.28);
        grad.setColorAt(0.0, QColor(255, 255, 255, 255));
        grad.setColorAt(0.68, QColor(242, 249, 255, 250));
        grad.setColorAt(1.0, QColor(200, 222, 245, 245));
        p.setPen(QPen(QColor(185, 210, 236, 175), 1.0));
        p.setBrush(grad);
        p.drawEllipse(QPointF(cx, cy), r, r);
    };

    p.save();
    p.translate(sm.x, sm.y);
    p.rotate(sm.tiltAngle * 57.2957795);

    const double baseCy = -sm.rBase;
    const double midCy = baseCy - sm.rBase * 0.78 - sm.rMid * 0.72;
    const double headCy = midCy - sm.rMid * 0.80 - sm.rHead * 0.76;

    // 1. Base ball
    drawSnowBall(0.0, baseCy, sm.rBase);

    // 2. Twig arms & middle ball
    if (sm.stage >= 2) {
        if (sm.stage >= 3) {
            QPen twigPen(QColor(107, 68, 35), std::max(1.8, sm.rMid * 0.13), Qt::SolidLine, Qt::RoundCap);
            p.setPen(twigPen);
            // Left arm
            const double lx0 = -sm.rMid * 0.82;
            const double ly0 = midCy - sm.rMid * 0.15;
            p.drawLine(QPointF(lx0, ly0), QPointF(lx0 - sm.rMid * 1.05, ly0 - sm.rMid * 0.55));
            p.drawLine(QPointF(lx0 - sm.rMid * 0.72, ly0 - sm.rMid * 0.38),
                       QPointF(lx0 - sm.rMid * 0.95, ly0 - sm.rMid * 0.85));
            // Right arm
            const double rx0 = sm.rMid * 0.82;
            const double ry0 = midCy - sm.rMid * 0.15;
            p.drawLine(QPointF(rx0, ry0), QPointF(rx0 + sm.rMid * 1.05, ry0 - sm.rMid * 0.50));
            p.drawLine(QPointF(rx0 + sm.rMid * 0.75, ry0 - sm.rMid * 0.36),
                       QPointF(rx0 + sm.rMid * 0.98, ry0 - sm.rMid * 0.82));
        }

        drawSnowBall(0.0, midCy, sm.rMid);

        // Coal buttons on chest when complete
        if (sm.stage >= 3) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(34, 40, 52));
            const double btnR = std::max(1.7, sm.rMid * 0.11);
            p.drawEllipse(QPointF(0.0, midCy - sm.rMid * 0.22), btnR, btnR);
            p.drawEllipse(QPointF(0.0, midCy + sm.rMid * 0.18), btnR, btnR);
        }
    }

    // 3. Head, scarf, face, carrot nose, hat
    if (sm.stage >= 3) {
        drawSnowBall(0.0, headCy, sm.rHead);

        // Cozy scarf at neck
        const double neckY = midCy - sm.rMid * 0.76;
        const double scarfW = sm.rHead * 1.65;
        const double scarfH = std::max(4.5, sm.rHead * 0.38);
        const double flutter = std::sin(simTime * 2.8 + sm.swayPhase) * 2.2;

        p.setPen(QPen(scarfDark, 0.9));
        p.setBrush(scarfColor);
        // Trailing scarf tail
        QPainterPath tail;
        tail.moveTo(scarfW * 0.18, neckY);
        tail.quadTo(scarfW * 0.45 + flutter, neckY + scarfH * 1.4, scarfW * 0.34 + flutter, neckY + scarfH * 2.7);
        tail.lineTo(scarfW * 0.12 + flutter, neckY + scarfH * 2.5);
        tail.quadTo(scarfW * 0.20, neckY + scarfH * 1.2, scarfW * 0.02, neckY);
        tail.closeSubpath();
        p.drawPath(tail);

        // Scarf neck wrap
        p.drawRoundedRect(QRectF(-scarfW * 0.5, neckY - scarfH * 0.5, scarfW, scarfH), scarfH * 0.45, scarfH * 0.45);

        // Coal eyes
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(28, 34, 46));
        const double eyeR = std::max(1.5, sm.rHead * 0.13);
        const double eyeY = headCy - sm.rHead * 0.18;
        const double eyeDx = sm.rHead * 0.34;
        p.drawEllipse(QPointF(-eyeDx, eyeY), eyeR, eyeR);
        p.drawEllipse(QPointF(eyeDx, eyeY), eyeR, eyeR);
        p.setBrush(QColor(255, 255, 255, 210));
        p.drawEllipse(QPointF(-eyeDx - eyeR * 0.25, eyeY - eyeR * 0.25), eyeR * 0.32, eyeR * 0.32);
        p.drawEllipse(QPointF(eyeDx - eyeR * 0.25, eyeY - eyeR * 0.25), eyeR * 0.32, eyeR * 0.32);

        // Smile dots
        p.setBrush(QColor(34, 40, 52));
        const double smileDotR = std::max(1.0, sm.rHead * 0.075);
        for (int s = -2; s <= 2; ++s) {
            const double ang = s * 0.32;
            const double sx = std::sin(ang) * sm.rHead * 0.42;
            const double sy = headCy + sm.rHead * 0.22 + std::cos(ang) * sm.rHead * 0.14;
            p.drawEllipse(QPointF(sx, sy), smileDotR, smileDotR);
        }

        // Carrot nose
        QPainterPath carrot;
        const double noseY = headCy + sm.rHead * 0.02;
        carrot.moveTo(0.0, noseY - sm.rHead * 0.12);
        carrot.lineTo(sm.rHead * 0.72, noseY + sm.rHead * 0.05);
        carrot.lineTo(0.0, noseY + sm.rHead * 0.14);
        carrot.closeSubpath();
        p.setPen(QPen(QColor(200, 82, 12), 0.7));
        p.setBrush(QColor(255, 128, 30));
        p.drawPath(carrot);

        // Cozy Hat!
        const double hatY = headCy - sm.rHead * 0.72;
        if (sm.hatStyle == 0) {
            // Knit winter beanie with fluffy pom-pom
            const double hw = sm.rHead * 1.55;
            const double hh = sm.rHead * 0.95;
            p.setPen(QPen(scarfDark, 0.9));
            p.setBrush(scarfColor);
            p.drawChord(QRectF(-hw * 0.5, hatY - hh * 0.75, hw, hh * 1.5), 0, 180 * 16);
            p.setBrush(scarfColor.lighter(115));
            p.drawRoundedRect(QRectF(-hw * 0.54, hatY - hh * 0.16, hw * 1.08, hh * 0.32), 3.0, 3.0);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(250, 252, 255));
            const double pomR = std::max(3.0, sm.rHead * 0.28);
            p.drawEllipse(QPointF(0.0, hatY - hh * 0.78), pomR, pomR);
        } else if (sm.hatStyle == 1) {
            // Classic dark top hat with colored ribbon
            const double brimW = sm.rHead * 1.85;
            const double crownW = sm.rHead * 1.15;
            const double crownH = sm.rHead * 0.95;
            p.setPen(QPen(QColor(20, 24, 32), 0.9));
            p.setBrush(QColor(42, 48, 60));
            p.drawRoundedRect(QRectF(-crownW * 0.5, hatY - crownH, crownW, crownH), 2.5, 2.5);
            p.setPen(Qt::NoPen);
            p.setBrush(scarfColor);
            p.drawRect(QRectF(-crownW * 0.5 + 0.5, hatY - crownH * 0.28, crownW - 1.0, crownH * 0.22));
            p.setPen(QPen(QColor(20, 24, 32), 0.9));
            p.setBrush(QColor(42, 48, 60));
            p.drawRoundedRect(QRectF(-brimW * 0.5, hatY - 2.0, brimW, 4.5), 2.0, 2.0);
        } else {
            // Cute tilted silver-blue bucket hat
            p.save();
            p.translate(0.0, hatY);
            p.rotate(-10.0);
            const double topW = sm.rHead * 0.95;
            const double botW = sm.rHead * 1.35;
            const double bh = sm.rHead * 0.90;
            QPainterPath bucket;
            bucket.moveTo(-topW * 0.5, -bh);
            bucket.lineTo(topW * 0.5, -bh);
            bucket.lineTo(botW * 0.5, 2.0);
            bucket.lineTo(-botW * 0.5, 2.0);
            bucket.closeSubpath();
            p.setPen(QPen(QColor(95, 118, 145), 1.0));
            p.setBrush(QColor(168, 192, 218));
            p.drawPath(bucket);
            p.restore();
        }
    }

    p.restore();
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
            static_cast<int>(std::floor(win->x + win->visualOffsetX - 16)),
            static_cast<int>(std::floor(win->y + win->liftY + win->visualOffsetY - TrackedWindow::kMaxSnowHeight - 8)),
            static_cast<int>(std::ceil(win->w + 32)),
            static_cast<int>(std::ceil(TrackedWindow::kMaxSnowHeight + 24))
        );
        if (!driftBounds.intersects(screenGeo)) continue;

        p.save();
        const QRegion clipRegion = m_engine->visibleClipForWindow(win, screenGeo).translated(-origin);
        p.setClipRegion(clipRegion);
        p.translate(-origin);
        drawSnowdrift(p, win->snowHeights, win->x + win->visualOffsetX,
                      win->y + win->liftY + win->visualOffsetY, win->w, win->shearOffset);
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

    // 3. Draw background & midground falling snowflakes (before snowmen for true depth)
    const double simT = m_engine->simTime();
    const double blurAmt = m_engine->motionBlur();
    const auto &flakes = m_engine->snowflakes();
    auto drawFlake = [&](const Snowflake &f) {
        const double d = f.radius * 2.8;
        const double speed = std::hypot(f.vx, f.vy);
        const double stretch = (blurAmt > 0.01 && speed > 18.0)
            ? (1.0 + blurAmt * std::clamp(speed / 90.0, 0.0, 4.8))
            : 1.0;
        const double cullR = d * 0.5 * stretch;
        if (f.x + cullR < screenGeo.left() || f.x - cullR > screenGeo.right() ||
            f.y + cullR < screenGeo.top() || f.y - cullR > screenGeo.bottom()) {
            return;
        }

        const double shimmer = (f.spriteIndex >= 4)
            ? (0.82 + 0.18 * std::sin(simT * 2.4 + f.shimmerPhase))
            : 1.0;
        const double energyFade = (stretch > 1.05) ? std::pow(stretch, -0.32) : 1.0;
        p.setOpacity(f.alpha * shimmer * energyFade);

        const QPixmap &sprite = m_sprites[std::clamp(f.spriteIndex, 0, 7)];
        if (stretch > 1.05) {
            const double velDeg = std::atan2(f.vy, f.vx) * 57.2957795;
            const double perpScale = 1.0 / std::sqrt(std::min(stretch, 2.4));
            p.save();
            p.translate(f.x, f.y);
            p.rotate(velDeg);
            p.scale(stretch, perpScale);
            if (f.spriteIndex >= 4) {
                p.rotate(f.rotation * 57.2957795 - velDeg);
            }
            p.drawPixmap(QRectF(-d * 0.5, -d * 0.5, d, d), sprite, QRectF(sprite.rect()));
            p.restore();
        } else if (f.spriteIndex >= 4) {
            p.save();
            p.translate(f.x, f.y);
            p.rotate(f.rotation * 57.2957795);
            p.drawPixmap(QRectF(-d * 0.5, -d * 0.5, d, d), sprite, QRectF(sprite.rect()));
            p.restore();
        } else {
            p.drawPixmap(QRectF(f.x - d * 0.5, f.y - d * 0.5, d, d), sprite, QRectF(sprite.rect()));
        }
    };

    p.save();
    p.translate(-origin);
    for (const Snowflake &f : flakes) {
        if (f.spriteIndex != 3) {
            drawFlake(f);
        }
    }
    p.restore();

    // 2.5. Draw snowmen (window-attached snowmen clip against higher-Z windows; taskbar/floor snowmen stay visible on top)
    const auto &snowmen = m_engine->snowmen();
    if (!snowmen.empty()) {
        for (const Snowman &sm : snowmen) {
            p.save();
            if (!sm.beingDragged && !sm.hostWindowId.isEmpty()) {
                if (const TrackedWindow *host = m_engine->findWindowById(sm.hostWindowId)) {
                    const QRegion clipRegion = m_engine->visibleClipForWindow(host, screenGeo).translated(-origin);
                    p.setClipRegion(clipRegion);
                }
            }
            p.translate(-origin);
            drawSnowman(p, sm, simT);
            p.restore();
        }
    }

    // 3b. Draw foreground soft bokeh flakes (in front of snowmen for depth-of-field)
    p.save();
    p.translate(-origin);
    for (const Snowflake &f : flakes) {
        if (f.spriteIndex == 3) {
            drawFlake(f);
        }
    }

    // 4. Draw shaken-off snow particles (clumps, flakes, powder mist)
    const auto &particles = m_engine->particles();
    for (const DislodgedParticle &pt : particles) {
        const double d = pt.radius * 2.8;
        const double speed = std::hypot(pt.vx, pt.vy);
        const double pStretch = (blurAmt > 0.01 && speed > 40.0)
            ? (1.0 + blurAmt * std::clamp(speed / 130.0, 0.0, 3.2))
            : 1.0;
        const double cullR = d * 0.5 * pStretch;
        if (pt.x + cullR < screenGeo.left() || pt.x - cullR > screenGeo.right() ||
            pt.y + cullR < screenGeo.top() || pt.y - cullR > screenGeo.bottom()) {
            continue;
        }
        const double fadeWindow = (pt.kind == ParticleKind::Powder) ? 0.65 : 0.8;
        const double fade = std::clamp(1.0 - std::max(0.0, pt.life - (pt.maxLife - fadeWindow)) / fadeWindow, 0.0, 1.0);
        p.setOpacity(pt.alpha * fade * ((pStretch > 1.05) ? std::pow(pStretch, -0.25) : 1.0));

        if (pt.kind == ParticleKind::Clump) {
            const QPixmap &clump = m_clumpSprites[pt.shapeSeed & 3];
            p.save();
            p.translate(pt.x, pt.y);
            if (pStretch > 1.08) {
                const double velDeg = std::atan2(pt.vy, pt.vx) * 57.2957795;
                p.rotate(velDeg);
                p.scale(1.0 + (pStretch - 1.0) * 0.45, 0.92);
                p.rotate(pt.rotation * 57.2957795 - velDeg);
            } else {
                p.rotate(pt.rotation * 57.2957795);
            }
            p.drawPixmap(QRectF(-d * 0.5, -d * 0.5, d, d), clump, QRectF(clump.rect()));
            p.restore();
        } else if (pt.kind == ParticleKind::Powder) {
            const QPixmap &sprite = m_sprites[1];
            const double stretch = std::max(pStretch, (speed > 60.0) ? std::clamp(1.0 + speed / 260.0, 1.0, 1.85) : 1.0);
            if (stretch > 1.04) {
                const double angle = std::atan2(pt.vy, pt.vx) * 57.2957795;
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
            if (pStretch > 1.05) {
                const double angle = std::atan2(pt.vy, pt.vx) * 57.2957795;
                p.save();
                p.translate(pt.x, pt.y);
                p.rotate(angle);
                p.scale(pStretch, 1.0 / std::sqrt(std::min(pStretch, 2.2)));
                p.drawPixmap(QRectF(-d * 0.5, -d * 0.5, d, d), sprite, QRectF(sprite.rect()));
                p.restore();
            } else {
                p.drawPixmap(QRectF(pt.x - d * 0.5, pt.y - d * 0.5, d, d), sprite, QRectF(sprite.rect()));
            }
        }
    }
    p.restore();
    syncInputRegion(false);
}

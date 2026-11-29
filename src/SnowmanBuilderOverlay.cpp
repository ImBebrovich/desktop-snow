#include "SnowmanBuilderOverlay.h"
#include "SnowEngine.h"

#include <LayerShellQt/Window>
#include <QFont>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRadialGradient>
#include <QShowEvent>
#include <QWindow>
#include <cmath>

SnowmanBuilderOverlay::SnowmanBuilderOverlay(SnowEngine *engine, QScreen *screen, QWidget *parent)
    : QWidget(parent)
    , m_engine(engine)
    , m_screen(screen) {
    setWindowTitle(QStringLiteral("Desktop Snow Builder"));
    setWindowFlags(Qt::FramelessWindowHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);

    if (m_screen) {
        setGeometry(m_screen->geometry());
    }
    configureLayerShell();
}

void SnowmanBuilderOverlay::configureLayerShell() {
    if (m_layerConfigured) return;
    winId();
    QWindow *win = windowHandle();
    if (!win) return;

    if (m_screen) {
        win->setScreen(m_screen);
    }

    auto *layerWin = LayerShellQt::Window::get(win);
    if (layerWin) {
        layerWin->setLayer(LayerShellQt::Window::LayerOverlay);
        const LayerShellQt::Window::Anchors anchors =
            LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop) |
            LayerShellQt::Window::AnchorBottom |
            LayerShellQt::Window::AnchorLeft |
            LayerShellQt::Window::AnchorRight;
        layerWin->setAnchors(anchors);
        layerWin->setExclusiveZone(-1);
        layerWin->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
        layerWin->setActivateOnShow(true);
        layerWin->setScope(QStringLiteral("desktop-snow-builder"));
        if (m_screen) {
            layerWin->setScreen(m_screen);
        }
        m_layerConfigured = true;
    }
}

void SnowmanBuilderOverlay::showEvent(QShowEvent *event) {
    configureLayerShell();
    QWidget::showEvent(event);
    activateWindow();
    setFocus(Qt::OtherFocusReason);
}

void SnowmanBuilderOverlay::mousePressEvent(QMouseEvent *event) {
    if (!m_engine) return;
    if (event->button() == Qt::RightButton) {
        hide();
        m_engine->cancelSnowmanBuild();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        const QPointF globalPos = event->globalPosition();
        m_engine->beginRollBall(globalPos.x(), globalPos.y());
        update();
    }
}

void SnowmanBuilderOverlay::mouseMoveEvent(QMouseEvent *event) {
    if (!m_engine) return;
    const QPointF globalPos = event->globalPosition();
    m_engine->moveRollBall(globalPos.x(), globalPos.y());
    update();
}

void SnowmanBuilderOverlay::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_engine) return;
    if (event->button() == Qt::LeftButton) {
        const QPointF globalPos = event->globalPosition();
        const bool finished = m_engine->endRollBall(globalPos.x(), globalPos.y());
        if (finished) {
            hide();
        } else {
            update();
        }
    }
}

void SnowmanBuilderOverlay::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape && m_engine) {
        hide();
        m_engine->cancelSnowmanBuild();
        return;
    }
    QWidget::keyPressEvent(event);
}

void SnowmanBuilderOverlay::paintEvent(QPaintEvent *) {
    if (!m_engine || !m_engine->isBuildingSnowman()) return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRect screenGeo = m_screen ? m_screen->geometry() : rect();
    const QPoint origin = screenGeo.topLeft();
    const SnowballRollPreview &roll = m_engine->rollPreview();

    // Very subtle dim vignette or hint pill at top center
    QString hint;
    if (roll.stage == 0) {
        hint = QStringLiteral("❄ Лепка снеговика (1/3 — основание): зажмите ЛКМ и покатайте снежок • ПКМ / Esc — отмена");
    } else if (roll.stage == 1) {
        hint = QStringLiteral("❄ Лепка снеговика (2/3 — туловище): скатайте второй ком и отпустите • ПКМ / Esc — отмена");
    } else {
        hint = QStringLiteral("❄ Лепка снеговика (3/3 — голова): скатайте верхний ком и отпустите • ПКМ / Esc — отмена");
    }

    QFont font = p.font();
    font.setPointSize(11);
    font.setBold(true);
    p.setFont(font);
    const QFontMetrics fm(font);
    const int textW = fm.horizontalAdvance(hint);
    const QRectF pill(
        (width() - textW - 36) * 0.5,
        18.0,
        textW + 36.0,
        36.0
    );
    p.setPen(QPen(QColor(255, 255, 255, 110), 1.2));
    p.setBrush(QColor(18, 28, 45, 195));
    p.drawRoundedRect(pill, 18.0, 18.0);
    p.setPen(QColor(245, 250, 255));
    p.drawText(pill, Qt::AlignCenter, hint);

    // Draw ghost guide circle on the target snowman-in-progress
    p.save();
    p.translate(-origin);

    if (roll.stage >= 1 && !roll.targetSnowmanId.isEmpty()) {
        for (const Snowman &sm : m_engine->snowmen()) {
            if (sm.id == roll.targetSnowmanId) {
                const double targetR = (roll.stage == 1) ? sm.rBase * 0.72 : sm.rMid * 0.68;
                const double baseCy = sm.y - sm.rBase;
                const double midCy = baseCy - sm.rBase * 0.78 - sm.rMid * 0.72;
                const double gx = sm.x;
                const double gy = (roll.stage == 1)
                    ? (baseCy - sm.rBase * 0.78 - targetR * 0.72)
                    : (midCy - sm.rMid * 0.78 - targetR * 0.75);

                QPen ghostPen(QColor(210, 238, 255, 190), 2.0, Qt::DashLine);
                p.setPen(ghostPen);
                p.setBrush(QColor(255, 255, 255, 36));
                p.drawEllipse(QPointF(gx, gy), targetR, targetR);
                break;
            }
        }
    }

    // Draw rolling snowball under cursor
    if (roll.dragging) {
        const double r = roll.radius;
        QRadialGradient grad(roll.x - r * 0.28, roll.y - r * 0.30, r * 1.25);
        grad.setColorAt(0.0, QColor(255, 255, 255, 255));
        grad.setColorAt(0.7, QColor(238, 247, 255, 245));
        grad.setColorAt(1.0, QColor(198, 222, 246, 235));
        p.setPen(QPen(QColor(255, 255, 255, 220), 1.4));
        p.setBrush(grad);
        p.drawEllipse(QPointF(roll.x, roll.y), r, r);

        // Rolling texture highlight marks
        p.save();
        p.translate(roll.x, roll.y);
        p.rotate(roll.rollAngle * 57.2957795);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(210, 230, 250, 120));
        p.drawEllipse(QPointF(r * 0.35, 0), r * 0.16, r * 0.12);
        p.drawEllipse(QPointF(-r * 0.25, r * 0.32), r * 0.14, r * 0.14);
        p.restore();
    }

    p.restore();
}

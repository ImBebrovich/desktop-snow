#pragma once

#include <QPixmap>
#include <QRegion>
#include <QScreen>
#include <QWidget>
#include <array>

class SnowEngine;

struct Snowman;

class SnowOverlayWindow : public QWidget {
    Q_OBJECT
public:
    SnowOverlayWindow(SnowEngine *engine, QScreen *screen, QWidget *parent = nullptr);
    ~SnowOverlayWindow() override = default;

    QScreen *targetScreen() const { return m_screen; }
    void configureLayerShell();

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void initSprites();
    QRegion computeDesiredInputRegion() const;
    void syncInputRegion(bool force = false);
    void applyInputRegion(const QRegion &region);
    void drawSnowdrift(QPainter &p, const std::vector<double> &heights, double originX,
                       double baseY, double totalWidth, double shearOffset) const;
    void drawSnowman(QPainter &p, const Snowman &sm, double simTime) const;

    SnowEngine *m_engine = nullptr;
    QScreen *m_screen = nullptr;
    std::array<QPixmap, 8> m_sprites;
    std::array<QPixmap, 4> m_clumpSprites;
    QRegion m_lastInputRegion;
    bool m_hasAppliedInputRegion = false;
    bool m_dragging = false;
    bool m_layerConfigured = false;
};

#pragma once

#include <QPixmap>
#include <QScreen>
#include <QWidget>
#include <array>

class SnowEngine;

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

private:
    void initSprites();
    void applyEmptyInputRegion();
    void drawSnowdrift(QPainter &p, const std::vector<double> &heights, double originX,
                       double baseY, double totalWidth, double shearOffset) const;

    SnowEngine *m_engine = nullptr;
    QScreen *m_screen = nullptr;
    std::array<QPixmap, 4> m_sprites;
    std::array<QPixmap, 4> m_clumpSprites;
    bool m_layerConfigured = false;
};

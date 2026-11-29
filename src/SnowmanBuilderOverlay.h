#pragma once

#include <QScreen>
#include <QWidget>

class SnowEngine;

class SnowmanBuilderOverlay : public QWidget {
    Q_OBJECT
public:
    SnowmanBuilderOverlay(SnowEngine *engine, QScreen *screen, QWidget *parent = nullptr);
    ~SnowmanBuilderOverlay() override = default;

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void configureLayerShell();

    SnowEngine *m_engine = nullptr;
    QScreen *m_screen = nullptr;
    bool m_layerConfigured = false;
};

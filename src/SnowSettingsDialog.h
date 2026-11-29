#pragma once

#include <QDialog>

class QLabel;
class QSlider;
class QSpinBox;
class SnowEngine;

class SnowSettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SnowSettingsDialog(SnowEngine *engine, QWidget *parent = nullptr);
    ~SnowSettingsDialog() override = default;

    void syncFromEngine();

private:
    void updateLabels();

    SnowEngine *m_engine = nullptr;
    QSlider *m_countSlider = nullptr;
    QSpinBox *m_countSpin = nullptr;
    QSlider *m_angleSlider = nullptr;
    QSlider *m_speedSlider = nullptr;
    QSlider *m_blurSlider = nullptr;
    QLabel *m_angleValue = nullptr;
    QLabel *m_speedValue = nullptr;
    QLabel *m_blurValue = nullptr;
    bool m_updating = false;
};

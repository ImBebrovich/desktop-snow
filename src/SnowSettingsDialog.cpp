#include "SnowSettingsDialog.h"
#include "SnowEngine.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

SnowSettingsDialog::SnowSettingsDialog(SnowEngine *engine, QWidget *parent)
    : QDialog(parent)
    , m_engine(engine) {
    setWindowTitle(QStringLiteral("Настройки снега"));
    setAttribute(Qt::WA_QuitOnClose, false);
    setMinimumWidth(380);

    auto *root = new QVBoxLayout(this);
    root->setSpacing(14);
    root->setContentsMargins(18, 16, 18, 16);

    auto *form = new QFormLayout();
    form->setSpacing(12);

    auto makeRow = [&](const QString &title, int minVal, int maxVal, QSlider *&slider, QLabel *&valLabel) {
        auto *row = new QHBoxLayout();
        slider = new QSlider(Qt::Horizontal, this);
        slider->setRange(minVal, maxVal);
        valLabel = new QLabel(this);
        valLabel->setMinimumWidth(115);
        valLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(slider, 1);
        row->addWidget(valLabel);
        form->addRow(title, row);
    };

    {
        auto *countRow = new QHBoxLayout();
        m_countSlider = new QSlider(Qt::Horizontal, this);
        m_countSlider->setRange(0, 2000);
        m_countSlider->setSingleStep(10);
        m_countSlider->setPageStep(100);
        m_countSlider->setTickPosition(QSlider::TicksBelow);
        m_countSlider->setTickInterval(500);

        m_countSpin = new QSpinBox(this);
        m_countSpin->setRange(0, 50000);
        m_countSpin->setSingleStep(50);
        m_countSpin->setSuffix(QStringLiteral(" шт."));
        m_countSpin->setMinimumWidth(115);
        m_countSpin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

        countRow->addWidget(m_countSlider, 1);
        countRow->addWidget(m_countSpin);
        form->addRow(QStringLiteral("Количество снега:"), countRow);
    }

    makeRow(QStringLiteral("Угол падения:"), -60, 60, m_angleSlider, m_angleValue);
    m_angleSlider->setTickPosition(QSlider::TicksBelow);
    m_angleSlider->setTickInterval(30);

    makeRow(QStringLiteral("Скорость:"), 25, 300, m_speedSlider, m_speedValue);
    m_speedSlider->setTickPosition(QSlider::TicksBelow);
    m_speedSlider->setTickInterval(50);

    makeRow(QStringLiteral("Размытие в движении:"), 0, 100, m_blurSlider, m_blurValue);
    m_blurSlider->setTickPosition(QSlider::TicksBelow);
    m_blurSlider->setTickInterval(25);

    root->addLayout(form);

    auto *buttons = new QHBoxLayout();
    auto *resetBtn = new QPushButton(QStringLiteral("По умолчанию"), this);
    auto *closeBtn = new QPushButton(QStringLiteral("Готово"), this);
    closeBtn->setDefault(true);
    buttons->addWidget(resetBtn);
    buttons->addStretch(1);
    buttons->addWidget(closeBtn);
    root->addLayout(buttons);

    connect(m_countSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_updating || !m_engine) return;
        m_updating = true;
        m_countSpin->setValue(val);
        m_updating = false;
        m_engine->setFlakeCount(val);
    });
    connect(m_countSpin, &QSpinBox::valueChanged, this, [this](int val) {
        if (m_updating || !m_engine) return;
        m_updating = true;
        if (val > m_countSlider->maximum()) {
            m_countSlider->setMaximum(val);
        }
        m_countSlider->setValue(val);
        m_updating = false;
        m_engine->setFlakeCount(val);
    });
    connect(m_angleSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_updating || !m_engine) return;
        m_engine->setFallAngleDeg(static_cast<double>(val));
        updateLabels();
    });
    connect(m_speedSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_updating || !m_engine) return;
        m_engine->setSpeedMultiplier(val / 100.0);
        updateLabels();
    });
    connect(m_blurSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_updating || !m_engine) return;
        m_engine->setMotionBlur(val / 100.0);
        updateLabels();
    });

    connect(resetBtn, &QPushButton::clicked, this, [this]() {
        if (!m_engine) return;
        m_countSlider->setMaximum(2000);
        m_engine->setFlakeCount(300);
        m_engine->setFallAngleDeg(0.0);
        m_engine->setSpeedMultiplier(1.0);
        m_engine->setMotionBlur(0.25);
        syncFromEngine();
    });
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::hide);

    if (m_engine) {
        connect(m_engine, &SnowEngine::stateChanged, this, &SnowSettingsDialog::syncFromEngine);
    }

    syncFromEngine();
}

void SnowSettingsDialog::syncFromEngine() {
    if (!m_engine) return;
    m_updating = true;
    const int count = m_engine->flakeCount();
    if (count > m_countSlider->maximum()) {
        m_countSlider->setMaximum(count);
    }
    m_countSlider->setValue(count);
    m_countSpin->setValue(count);
    m_angleSlider->setValue(static_cast<int>(std::lround(m_engine->fallAngleDeg())));
    m_speedSlider->setValue(static_cast<int>(std::lround(m_engine->speedMultiplier() * 100.0)));
    m_blurSlider->setValue(static_cast<int>(std::lround(m_engine->motionBlur() * 100.0)));
    updateLabels();
    m_updating = false;
}

void SnowSettingsDialog::updateLabels() {
    const int angle = m_angleSlider->value();
    if (angle == 0) {
        m_angleValue->setText(QStringLiteral("0° (прямо)"));
    } else if (angle > 0) {
        m_angleValue->setText(QStringLiteral("+%1° (вправо)").arg(angle));
    } else {
        m_angleValue->setText(QStringLiteral("%1° (влево)").arg(angle));
    }

    m_speedValue->setText(QStringLiteral("%1%").arg(m_speedSlider->value()));
    m_blurValue->setText(QStringLiteral("%1%").arg(m_blurSlider->value()));
}

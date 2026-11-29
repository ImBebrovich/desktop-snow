#include "DBusBridge.h"
#include "SnowEngine.h"
#include "SnowOverlayWindow.h"
#include "SnowSettingsDialog.h"
#include "SnowmanBuilderOverlay.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCoreApplication>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace {

QIcon createSnowflakeTrayIcon() {
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    p.translate(32, 32);
    QPen mainPen(QColor(235, 246, 255), 3.6, Qt::SolidLine, Qt::RoundCap);
    QPen branchPen(QColor(180, 220, 255), 2.6, Qt::SolidLine, Qt::RoundCap);
    for (int i = 0; i < 6; ++i) {
        p.save();
        p.rotate(i * 60.0);
        p.setPen(mainPen);
        p.drawLine(QPointF(0, 0), QPointF(0, -24));
        p.setPen(branchPen);
        p.drawLine(QPointF(0, -13), QPointF(-7, -19));
        p.drawLine(QPointF(0, -13), QPointF(7, -19));
        p.restore();
    }
    p.setBrush(QColor(255, 255, 255));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(0, 0), 4.2, 4.2);

    return QIcon(pm);
}

QString findKWinScriptPath() {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir::homePath() + QStringLiteral("/.local/share/desktop-snow/kwin-tracker.js"),
        appDir + QStringLiteral("/kwin-tracker.js"),
        appDir + QStringLiteral("/../share/desktop-snow/kwin-tracker.js"),
        QDir::currentPath() + QStringLiteral("/kwin-tracker.js")
    };
    for (const QString &path : candidates) {
        if (QFileInfo::exists(path)) {
            return QFileInfo(path).absoluteFilePath();
        }
    }
    return candidates.first();
}

QString autostartFilePath() {
    return QDir::homePath() + QStringLiteral("/.config/autostart/desktop-snow.desktop");
}

bool isAutostartEnabled() {
    return QFileInfo::exists(autostartFilePath());
}

void setAutostartEnabled(bool enabled) {
    const QString path = autostartFilePath();
    if (!enabled) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        const QString execPath = QCoreApplication::applicationFilePath();
        const QByteArray content = QStringLiteral(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Desktop Snow\n"
            "Name[ru]=Снег на рабочем столе\n"
            "Comment=Snowflakes falling and accumulating on top of windows\n"
            "Exec=%1\n"
            "Icon=weather-snow\n"
            "Terminal=false\n"
            "X-GNOME-Autostart-enabled=true\n"
        ).arg(execPath).toUtf8();
        f.write(content);
    }
}

constexpr auto kAppVersion = "0.2.0";

void printHelp() {
    std::printf(
        "Desktop Snow %s — Falling snow overlay for KDE Plasma 6 (Wayland)\n\n"
        "Usage: desktop-snow [OPTION]\n\n"
        "Options:\n"
        "  --passthrough     Start with snow falling through windows\n"
        "  --toggle          Toggle snowfall on a running instance via D-Bus\n"
        "  --clear           Shake/clear all accumulated snow on a running instance\n"
        "  --build-snowman   Start interactive snowman builder on a running instance\n"
        "  --status          Print JSON status of a running instance and exit\n"
        "  --restart         Stop any running instance and start a new one\n"
        "  --quit            Stop a running instance and exit\n"
        "  -h, --help        Show this help message and exit\n"
        "  -v, --version     Show version and exit\n",
        kAppVersion
    );
}

QDBusInterface connectRunningService() {
    return QDBusInterface(
        QStringLiteral("org.bebrovich.DesktopSnow"),
        QStringLiteral("/Snow"),
        QStringLiteral("org.bebrovich.DesktopSnow")
    );
}

} // namespace

int main(int argc, char *argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            printHelp();
            return 0;
        }
        if (std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0) {
            std::printf("desktop-snow %s\n", kAppVersion);
            return 0;
        }
    }

    if (qEnvironmentVariableIsSet("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "wayland");
    }
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("desktop-snow"));
    app.setApplicationVersion(QString::fromLatin1(kAppVersion));
    app.setDesktopFileName(QStringLiteral("desktop-snow"));
    app.setQuitOnLastWindowClosed(false);

    const QStringList args = app.arguments();
    if (args.contains(QStringLiteral("--restart"))) {
        QDBusInterface existing = connectRunningService();
        if (existing.isValid()) {
            existing.call(QStringLiteral("quitApp"));
            QThread::msleep(350);
        }
    } else if (args.contains(QStringLiteral("--quit"))) {
        QDBusInterface existing = connectRunningService();
        if (existing.isValid()) {
            existing.call(QStringLiteral("quitApp"));
        }
        return 0;
    } else if (args.contains(QStringLiteral("--toggle"))) {
        QDBusInterface existing = connectRunningService();
        if (!existing.isValid()) return 1;
        existing.call(QStringLiteral("toggleSnow"));
        return 0;
    } else if (args.contains(QStringLiteral("--clear"))) {
        QDBusInterface existing = connectRunningService();
        if (!existing.isValid()) return 1;
        existing.call(QStringLiteral("clearSnow"));
        return 0;
    } else if (args.contains(QStringLiteral("--build-snowman"))) {
        QDBusInterface existing = connectRunningService();
        if (!existing.isValid()) return 1;
        existing.call(QStringLiteral("startSnowmanBuilder"));
        return 0;
    } else if (args.contains(QStringLiteral("--status"))) {
        QDBusInterface existing = connectRunningService();
        if (!existing.isValid()) return 1;
        QDBusReply<QString> reply = existing.call(QStringLiteral("statusJson"));
        if (!reply.isValid()) return 1;
        std::printf("%s\n", reply.value().toUtf8().constData());
        return 0;
    }

    SnowEngine engine;
    {
        QSettings settings(QStringLiteral("desktop-snow"), QStringLiteral("desktop-snow"));
        engine.setFallAngleDeg(settings.value(QStringLiteral("fallAngleDeg"), 0.0).toDouble());
        engine.setSpeedMultiplier(settings.value(QStringLiteral("speedMultiplier"), 1.0).toDouble());
        engine.setMotionBlur(settings.value(QStringLiteral("motionBlur"), 0.25).toDouble());
        const int savedIntensity = settings.value(QStringLiteral("intensity"), static_cast<int>(SnowIntensity::Medium)).toInt();
        engine.setIntensity(static_cast<SnowIntensity>(std::clamp(savedIntensity, 0, 2)));
        if (settings.contains(QStringLiteral("flakeCount"))) {
            engine.setFlakeCount(settings.value(QStringLiteral("flakeCount"), 300).toInt());
        }
        engine.setAccumulateOnWindows(settings.value(QStringLiteral("accumulateOnWindows"), true).toBool());
        engine.setBottomDriftEnabled(settings.value(QStringLiteral("bottomDriftEnabled"), false).toBool());
    }
    if (args.contains(QStringLiteral("--passthrough"))) {
        engine.setAccumulateOnWindows(false);
    }

    QObject::connect(&engine, &SnowEngine::stateChanged, &app, [&engine]() {
        QSettings settings(QStringLiteral("desktop-snow"), QStringLiteral("desktop-snow"));
        settings.setValue(QStringLiteral("fallAngleDeg"), engine.fallAngleDeg());
        settings.setValue(QStringLiteral("speedMultiplier"), engine.speedMultiplier());
        settings.setValue(QStringLiteral("motionBlur"), engine.motionBlur());
        settings.setValue(QStringLiteral("intensity"), static_cast<int>(engine.intensity()));
        settings.setValue(QStringLiteral("flakeCount"), engine.flakeCount());
        settings.setValue(QStringLiteral("accumulateOnWindows"), engine.accumulateOnWindows());
        settings.setValue(QStringLiteral("bottomDriftEnabled"), engine.bottomDriftEnabled());
    });
    DBusBridge bridge(&engine, findKWinScriptPath());
    if (!bridge.registerService()) {
        return 0;
    }
    QObject::connect(&bridge, &DBusBridge::quitRequested, &app, &QCoreApplication::quit);

    std::vector<std::unique_ptr<SnowOverlayWindow>> overlays;
    std::vector<QPointer<SnowmanBuilderOverlay>> builderOverlays;
    std::vector<QMetaObject::Connection> screenConnections;

    auto closeBuilderOverlays = [&]() {
        for (const auto &b : builderOverlays) {
            if (b) {
                b->hide();
                b->deleteLater();
            }
        }
        builderOverlays.clear();
    };

    auto syncBuilderOverlays = [&]() {
        if (engine.isBuildingSnowman()) {
            if (builderOverlays.empty()) {
                for (QScreen *screen : app.screens()) {
                    auto *b = new SnowmanBuilderOverlay(&engine, screen);
                    b->show();
                    builderOverlays.emplace_back(b);
                }
            }
        } else {
            closeBuilderOverlays();
        }
    };

    auto syncScreens = [&]() {
        for (const QMetaObject::Connection &conn : screenConnections) {
            QObject::disconnect(conn);
        }
        screenConnections.clear();
        overlays.clear();
        closeBuilderOverlays();
        QRectF totalBounds;
        std::vector<QRectF> screenRects;
        for (QScreen *screen : app.screens()) {
            const QRect g = screen->geometry();
            totalBounds = totalBounds.united(QRectF(g));
            screenRects.push_back(QRectF(g));

            auto w = std::make_unique<SnowOverlayWindow>(&engine, screen);
            w->show();
            overlays.push_back(std::move(w));

            screenConnections.push_back(
                QObject::connect(screen, &QScreen::geometryChanged, &app, [&engine, &app]() {
                    QRectF b;
                    std::vector<QRectF> rects;
                    for (QScreen *s : app.screens()) {
                        b = b.united(QRectF(s->geometry()));
                        rects.push_back(QRectF(s->geometry()));
                    }
                    engine.setVirtualBounds(b, rects);
                })
            );
        }
        engine.setVirtualBounds(totalBounds, screenRects);
        syncBuilderOverlays();
    };

    syncScreens();
    QObject::connect(&app, &QGuiApplication::screenAdded, &app, [&](QScreen *) { syncScreens(); });
    QObject::connect(&app, &QGuiApplication::screenRemoved, &app, [&](QScreen *) { syncScreens(); });
    QObject::connect(&engine, &SnowEngine::stateChanged, &app, syncBuilderOverlays, Qt::QueuedConnection);
    QObject::connect(&engine, &SnowEngine::snowmanBuildFinished, &app, syncBuilderOverlays, Qt::QueuedConnection);

    // Load KWin window tracker script once event loop starts
    QTimer::singleShot(150, &bridge, &DBusBridge::ensureKWinScriptLoaded);

    // System tray menu
    QSystemTrayIcon trayIcon(createSnowflakeTrayIcon(), &app);
    trayIcon.setToolTip(QStringLiteral("Снег на рабочем столе"));

    QMenu trayMenu;
    QAction *toggleAction = trayMenu.addAction(QStringLiteral("Снегопад включён"));
    toggleAction->setCheckable(true);
    toggleAction->setChecked(engine.isEnabled());
    QObject::connect(toggleAction, &QAction::toggled, &engine, &SnowEngine::setEnabled);
    QObject::connect(&engine, &SnowEngine::stateChanged, toggleAction, [&]() {
        toggleAction->setChecked(engine.isEnabled());
    });

    QAction *clearAction = trayMenu.addAction(QStringLiteral("Стряхнуть весь снег"));
    QObject::connect(clearAction, &QAction::triggered, &engine, [&]() {
        engine.clearAllSnow(true);
    });

    QAction *buildSnowmanAction = trayMenu.addAction(QStringLiteral("Слепить снеговика"));
    QObject::connect(buildSnowmanAction, &QAction::triggered, &engine, [&]() {
        engine.beginSnowmanBuild();
    });

    QAction *clearSnowmenAction = trayMenu.addAction(QStringLiteral("Убрать снеговиков"));
    clearSnowmenAction->setEnabled(!engine.snowmen().empty());
    QObject::connect(clearSnowmenAction, &QAction::triggered, &engine, [&]() {
        engine.clearSnowmen(true);
    });
    QObject::connect(&engine, &SnowEngine::stateChanged, clearSnowmenAction, [&]() {
        clearSnowmenAction->setEnabled(!engine.snowmen().empty());
    });

    trayMenu.addSeparator();

    QMenu *intensityMenu = trayMenu.addMenu(QStringLiteral("Интенсивность"));
    auto *intensityGroup = new QActionGroup(intensityMenu);
    intensityGroup->setExclusive(true);

    auto addIntensityItem = [&](const QString &label, SnowIntensity level) {
        QAction *act = intensityMenu->addAction(label);
        act->setCheckable(true);
        act->setChecked(engine.intensity() == level);
        intensityGroup->addAction(act);
        QObject::connect(act, &QAction::triggered, &engine, [&engine, level]() {
            engine.setIntensity(level);
        });
        QObject::connect(&engine, &SnowEngine::stateChanged, act, [act, &engine, level]() {
            act->setChecked(engine.intensity() == level);
        });
    };
    addIntensityItem(QStringLiteral("Лёгкий"), SnowIntensity::Light);
    addIntensityItem(QStringLiteral("Средний"), SnowIntensity::Medium);
    addIntensityItem(QStringLiteral("Метель"), SnowIntensity::Blizzard);

    QMenu *modeMenu = trayMenu.addMenu(QStringLiteral("Поведение на окнах"));
    auto *modeGroup = new QActionGroup(modeMenu);
    modeGroup->setExclusive(true);

    QAction *accumulateModeAction = modeMenu->addAction(QStringLiteral("Накапливаться сверху окон"));
    accumulateModeAction->setCheckable(true);
    accumulateModeAction->setChecked(engine.accumulateOnWindows());
    modeGroup->addAction(accumulateModeAction);
    QObject::connect(accumulateModeAction, &QAction::triggered, &engine, [&engine]() {
        engine.setAccumulateOnWindows(true);
    });

    QAction *passThroughModeAction = modeMenu->addAction(QStringLiteral("Проходить сквозь окна"));
    passThroughModeAction->setCheckable(true);
    passThroughModeAction->setChecked(!engine.accumulateOnWindows());
    modeGroup->addAction(passThroughModeAction);
    QObject::connect(passThroughModeAction, &QAction::triggered, &engine, [&engine]() {
        engine.setAccumulateOnWindows(false);
    });

    QObject::connect(&engine, &SnowEngine::stateChanged, &trayMenu, [&]() {
        accumulateModeAction->setChecked(engine.accumulateOnWindows());
        passThroughModeAction->setChecked(!engine.accumulateOnWindows());
    });

    QAction *bottomAction = trayMenu.addAction(QStringLiteral("Сугроб внизу экрана"));
    bottomAction->setCheckable(true);
    bottomAction->setChecked(engine.bottomDriftEnabled());
    QObject::connect(bottomAction, &QAction::toggled, &engine, &SnowEngine::setBottomDriftEnabled);

    SnowSettingsDialog settingsDialog(&engine);
    QAction *settingsAction = trayMenu.addAction(QStringLiteral("Настройки снега..."));
    QObject::connect(settingsAction, &QAction::triggered, &settingsDialog, [&settingsDialog]() {
        settingsDialog.syncFromEngine();
        settingsDialog.show();
        settingsDialog.raise();
        settingsDialog.activateWindow();
    });

    trayMenu.addSeparator();

    QAction *autostartAction = trayMenu.addAction(QStringLiteral("Автозапуск при входе"));
    autostartAction->setCheckable(true);
    autostartAction->setChecked(isAutostartEnabled());
    QObject::connect(autostartAction, &QAction::toggled, [](bool checked) {
        setAutostartEnabled(checked);
    });

    trayMenu.addSeparator();

    QAction *quitAction = trayMenu.addAction(QStringLiteral("Выход"));
    QObject::connect(quitAction, &QAction::triggered, &app, &QCoreApplication::quit);

    trayIcon.setContextMenu(&trayMenu);
    QObject::connect(&trayIcon, &QSystemTrayIcon::activated, [&](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            engine.setEnabled(!engine.isEnabled());
        }
    });
    trayIcon.show();

    // 60 FPS simulation & render loop (skips repaints when paused & settled)
    bool needsIdleRepaint = true;
    QObject::connect(&engine, &SnowEngine::stateChanged, &app, [&needsIdleRepaint]() {
        needsIdleRepaint = true;
    });
    QObject::connect(&bridge, &DBusBridge::windowsActivity, &app, [&needsIdleRepaint]() {
        needsIdleRepaint = true;
    });

    QElapsedTimer frameClock;
    frameClock.start();
    qint64 prevMs = frameClock.elapsed();

    QTimer renderTimer;
    renderTimer.setTimerType(Qt::PreciseTimer);
    renderTimer.setInterval(16);
    QObject::connect(&renderTimer, &QTimer::timeout, &app, [&]() {
        const qint64 nowMs = frameClock.elapsed();
        const double dt = (nowMs - prevMs) / 1000.0;
        prevMs = nowMs;

        if (!engine.hasActiveMotion() && !needsIdleRepaint) {
            return;
        }
        needsIdleRepaint = false;

        engine.step(dt);
        for (auto &w : overlays) {
            if (w && w->isVisible()) {
                w->update();
            }
        }
        for (auto &b : builderOverlays) {
            if (b && b->isVisible()) {
                b->update();
            }
        }
    });
    renderTimer.start();

    return app.exec();
}

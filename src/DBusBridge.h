#pragma once

#include <QDBusServiceWatcher>
#include <QObject>
#include <QString>

class SnowEngine;

class DBusBridge : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bebrovich.DesktopSnow")

public:
    explicit DBusBridge(SnowEngine *engine, const QString &kwinScriptPath, QObject *parent = nullptr);
    ~DBusBridge() override;

    bool registerService();
    void ensureKWinScriptLoaded();
    void unloadKWinScript();
    void refreshWobblyWindowsState();

public Q_SLOTS:
    Q_SCRIPTABLE void syncWindows(const QString &json);
    Q_SCRIPTABLE void windowUpdated(const QString &json);
    Q_SCRIPTABLE void windowRemoved(const QString &id);
    Q_SCRIPTABLE void toggleSnow();
    Q_SCRIPTABLE void clearSnow();
    Q_SCRIPTABLE void setIntensity(int level);
    Q_SCRIPTABLE void setFlakeCount(int count);
    Q_SCRIPTABLE void setFallAngle(double angleDeg);
    Q_SCRIPTABLE void setSpeedMultiplier(double multiplier);
    Q_SCRIPTABLE void setMotionBlur(double blur);
    Q_SCRIPTABLE void setPassThroughWindows(bool enabled);
    Q_SCRIPTABLE void startSnowmanBuilder();
    Q_SCRIPTABLE void clearSnowmen();
    Q_SCRIPTABLE void quitApp();
    Q_SCRIPTABLE QString statusJson();

Q_SIGNALS:
    void quitRequested();
    void windowsActivity();

private:
    SnowEngine *m_engine = nullptr;
    QString m_kwinScriptPath;
    QDBusServiceWatcher *m_kwinWatcher = nullptr;
};

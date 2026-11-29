#include "DBusBridge.h"
#include "SnowEngine.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTimer>

namespace {
constexpr auto kServiceName = "org.bebrovich.DesktopSnow";
constexpr auto kObjectPath = "/Snow";
constexpr auto kScriptPluginName = "desktop-snow-tracker";
} // namespace

DBusBridge::DBusBridge(SnowEngine *engine, const QString &kwinScriptPath, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_kwinScriptPath(kwinScriptPath) {
    m_kwinWatcher = new QDBusServiceWatcher(
        QStringLiteral("org.kde.KWin"),
        QDBusConnection::sessionBus(),
        QDBusServiceWatcher::WatchForRegistration,
        this
    );
    connect(m_kwinWatcher, &QDBusServiceWatcher::serviceRegistered, this, [this]() {
        QTimer::singleShot(400, this, &DBusBridge::ensureKWinScriptLoaded);
    });

    auto *effectsTimer = new QTimer(this);
    effectsTimer->setInterval(4000);
    connect(effectsTimer, &QTimer::timeout, this, &DBusBridge::refreshWobblyWindowsState);
    effectsTimer->start();
}

DBusBridge::~DBusBridge() {
    unloadKWinScript();
}

bool DBusBridge::registerService() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qWarning() << "Cannot connect to session D-Bus";
        return false;
    }
    if (!bus.registerService(QString::fromLatin1(kServiceName))) {
        qWarning() << "Failed to register D-Bus service" << kServiceName << "- already running?";
        return false;
    }
    if (!bus.registerObject(QString::fromLatin1(kObjectPath), this, QDBusConnection::ExportScriptableSlots)) {
        qWarning() << "Failed to register D-Bus object" << kObjectPath;
        return false;
    }
    return true;
}

void DBusBridge::ensureKWinScriptLoaded() {
    if (!QFileInfo::exists(m_kwinScriptPath)) {
        qWarning() << "KWin tracker script not found at:" << m_kwinScriptPath;
        return;
    }

    QDBusInterface scripting(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Scripting"),
        QStringLiteral("org.kde.kwin.Scripting"),
        QDBusConnection::sessionBus()
    );
    if (!scripting.isValid()) {
        qWarning() << "org.kde.KWin /Scripting interface not available yet";
        return;
    }

    QDBusReply<bool> isLoaded = scripting.call(QStringLiteral("isScriptLoaded"), QString::fromLatin1(kScriptPluginName));
    if (isLoaded.isValid() && isLoaded.value()) {
        scripting.call(QStringLiteral("unloadScript"), QString::fromLatin1(kScriptPluginName));
    }

    QDBusReply<int> scriptId = scripting.call(
        QStringLiteral("loadScript"),
        m_kwinScriptPath,
        QString::fromLatin1(kScriptPluginName)
    );
    if (!scriptId.isValid() || scriptId.value() < 0) {
        qWarning() << "Failed to load KWin tracker script:" << scriptId.error().message();
        return;
    }

    const QString scriptObjPath = QStringLiteral("/Scripting/Script%1").arg(scriptId.value());
    QDBusInterface scriptObj(
        QStringLiteral("org.kde.KWin"),
        scriptObjPath,
        QStringLiteral("org.kde.kwin.Script"),
        QDBusConnection::sessionBus()
    );
    if (scriptObj.isValid()) {
        scriptObj.call(QStringLiteral("run"));
    }
    scripting.call(QStringLiteral("start"));
    refreshWobblyWindowsState();
}

void DBusBridge::refreshWobblyWindowsState() {
    if (!m_engine) return;

    bool enabled = false;
    bool resolved = false;

    QDBusInterface effects(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        QDBusConnection::sessionBus()
    );
    if (effects.isValid()) {
        QDBusReply<bool> reply = effects.call(QStringLiteral("isEffectLoaded"), QStringLiteral("wobblywindows"));
        if (reply.isValid()) {
            enabled = reply.value();
            resolved = true;
        }
    }

    if (!resolved) {
        const QString kwinRc = QDir::homePath() + QStringLiteral("/.config/kwinrc");
        if (QFileInfo::exists(kwinRc)) {
            QSettings cfg(kwinRc, QSettings::IniFormat);
            cfg.beginGroup(QStringLiteral("Plugins"));
            enabled = cfg.value(QStringLiteral("wobblywindowsEnabled"), false).toBool();
            cfg.endGroup();
        }
    }

    m_engine->setWobblyWindowsEnabled(enabled);
}

void DBusBridge::unloadKWinScript() {
    QDBusInterface scripting(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Scripting"),
        QStringLiteral("org.kde.kwin.Scripting"),
        QDBusConnection::sessionBus()
    );
    if (scripting.isValid()) {
        scripting.call(QStringLiteral("unloadScript"), QString::fromLatin1(kScriptPluginName));
    }
}

void DBusBridge::syncWindows(const QString &json) {
    if (m_engine) {
        m_engine->syncWindowsFromJson(json);
        emit windowsActivity();
    }
}

void DBusBridge::windowUpdated(const QString &json) {
    if (m_engine) {
        m_engine->updateWindowFromJson(json);
        emit windowsActivity();
    }
}

void DBusBridge::windowRemoved(const QString &id) {
    if (m_engine) {
        m_engine->removeWindowById(id);
        emit windowsActivity();
    }
}

void DBusBridge::toggleSnow() {
    if (m_engine) {
        m_engine->setEnabled(!m_engine->isEnabled());
    }
}

void DBusBridge::clearSnow() {
    if (m_engine) {
        m_engine->clearAllSnow(true);
    }
}

void DBusBridge::setIntensity(int level) {
    if (!m_engine) return;
    if (level <= 0) m_engine->setIntensity(SnowIntensity::Light);
    else if (level == 1) m_engine->setIntensity(SnowIntensity::Medium);
    else m_engine->setIntensity(SnowIntensity::Blizzard);
}

void DBusBridge::setFlakeCount(int count) {
    if (m_engine) {
        m_engine->setFlakeCount(count);
    }
}

void DBusBridge::setFallAngle(double angleDeg) {
    if (m_engine) {
        m_engine->setFallAngleDeg(angleDeg);
    }
}

void DBusBridge::setSpeedMultiplier(double multiplier) {
    if (m_engine) {
        m_engine->setSpeedMultiplier(multiplier);
    }
}

void DBusBridge::setMotionBlur(double blur) {
    if (m_engine) {
        m_engine->setMotionBlur(blur);
    }
}

void DBusBridge::setPassThroughWindows(bool enabled) {
    if (m_engine) {
        m_engine->setAccumulateOnWindows(!enabled);
    }
}

void DBusBridge::startSnowmanBuilder() {
    if (m_engine) {
        m_engine->beginSnowmanBuild();
    }
}

void DBusBridge::clearSnowmen() {
    if (m_engine) {
        m_engine->clearSnowmen(true);
    }
}

void DBusBridge::quitApp() {
    emit quitRequested();
}

QString DBusBridge::statusJson() {
    QJsonObject root;
    if (!m_engine) {
        return QStringLiteral("{}");
    }
    root[QStringLiteral("enabled")] = m_engine->isEnabled();
    root[QStringLiteral("passThroughWindows")] = !m_engine->accumulateOnWindows();
    root[QStringLiteral("targetFlakes")] = m_engine->flakeCount();
    root[QStringLiteral("fallAngleDeg")] = m_engine->fallAngleDeg();
    root[QStringLiteral("speedMultiplier")] = m_engine->speedMultiplier();
    root[QStringLiteral("motionBlur")] = m_engine->motionBlur();
    root[QStringLiteral("wobblyWindowsEnabled")] = m_engine->wobblyWindowsEnabled();
    root[QStringLiteral("buildingSnowman")] = m_engine->isBuildingSnowman();
    root[QStringLiteral("snowmen")] = static_cast<int>(m_engine->snowmen().size());
    root[QStringLiteral("flakes")] = static_cast<int>(m_engine->snowflakes().size());
    root[QStringLiteral("particles")] = static_cast<int>(m_engine->particles().size());

    QJsonArray wins;
    for (const TrackedWindow *w : m_engine->sortedVisibleWindows()) {
        QJsonObject wo;
        wo[QStringLiteral("id")] = w->id;
        wo[QStringLiteral("x")] = w->x;
        wo[QStringLiteral("y")] = w->y;
        wo[QStringLiteral("w")] = w->w;
        wo[QStringLiteral("h")] = w->h;
        wo[QStringLiteral("z")] = w->z;
        wo[QStringLiteral("maxSnow")] = w->maxSnow();
        wo[QStringLiteral("shakeEnergy")] = w->shakeEnergy;
        wins.append(wo);
    }
    root[QStringLiteral("windows")] = wins;
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

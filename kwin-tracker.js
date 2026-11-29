// KWin 6 window tracker script for Desktop Snow
// Sends window geometry, stacking order, and visibility updates via DBus.

const DBUS_SERVICE = "org.bebrovich.DesktopSnow";
const DBUS_PATH = "/Snow";
const DBUS_IFACE = "org.bebrovich.DesktopSnow";

function safeConnect(obj, signalName, handler) {
    if (obj && obj[signalName] && typeof obj[signalName].connect === "function") {
        obj[signalName].connect(handler);
    }
}

function isTrackable(w) {
    if (!w || w.deleted) {
        return false;
    }
    if (w.desktopWindow || w.popupWindow || w.tooltip ||
        w.notification || w.onScreenDisplay || w.criticalNotification ||
        w.appletPopup || w.splash || w.comboBox || w.dndIcon ||
        w.menu || w.dropdownMenu || w.popupMenu || w.outline) {
        return false;
    }
    if (w.resourceName === "desktop-snow" || w.desktopFileName === "desktop-snow") {
        return false;
    }
    return Boolean(w.normalWindow || w.dialog || w.utility || w.dock);
}

function isWindowVisible(w) {
    if (!isTrackable(w)) {
        return false;
    }
    if (workspace.showingDesktop) {
        return false;
    }
    if (w.minimized || w.hidden || w.fullScreen) {
        return false;
    }
    if (!w.onAllDesktops && w.desktops && w.desktops.length > 0) {
        const curDesktop = workspace.currentDesktopForScreen(w.output);
        if (!w.desktops.includes(curDesktop)) {
            return false;
        }
    }
    if (w.activities && w.activities.length > 0) {
        if (!w.activities.includes(workspace.currentActivity)) {
            return false;
        }
    }
    return true;
}

function serializeWindow(w) {
    const g = w.frameGeometry;
    return {
        id: String(w.internalId),
        x: g.x,
        y: g.y,
        w: g.width,
        h: g.height,
        z: w.stackingOrder,
        visible: isWindowVisible(w),
        minimized: Boolean(w.minimized),
        moving: Boolean(w.move),
        resizing: Boolean(w.resize),
        fullScreen: Boolean(w.fullScreen),
        dock: Boolean(w.dock)
    };
}

function syncAll() {
    const list = [];
    const windows = workspace.windowList();
    for (let i = 0; i < windows.length; i++) {
        const w = windows[i];
        if (isTrackable(w)) {
            list.push(serializeWindow(w));
        }
    }
    callDBus(DBUS_SERVICE, DBUS_PATH, DBUS_IFACE, "syncWindows", JSON.stringify(list));
}

function sendWindowUpdate(w) {
    if (!isTrackable(w)) {
        return;
    }
    callDBus(DBUS_SERVICE, DBUS_PATH, DBUS_IFACE, "windowUpdated", JSON.stringify(serializeWindow(w)));
}

function hookWindow(w) {
    if (!isTrackable(w) || w.__desktopSnowHooked) {
        return;
    }
    w.__desktopSnowHooked = true;

    safeConnect(w, "frameGeometryChanged", () => sendWindowUpdate(w));
    safeConnect(w, "interactiveMoveResizeStepped", () => sendWindowUpdate(w));
    safeConnect(w, "interactiveMoveResizeFinished", () => sendWindowUpdate(w));
    safeConnect(w, "moveResizedChanged", () => sendWindowUpdate(w));
    safeConnect(w, "quickTileModeChanged", () => sendWindowUpdate(w));
    safeConnect(w, "maximizedChanged", () => sendWindowUpdate(w));
    safeConnect(w, "minimizedChanged", () => sendWindowUpdate(w));
    safeConnect(w, "hiddenChanged", () => sendWindowUpdate(w));
    safeConnect(w, "fullScreenChanged", () => sendWindowUpdate(w));
    safeConnect(w, "desktopsChanged", () => sendWindowUpdate(w));
    safeConnect(w, "activitiesChanged", () => sendWindowUpdate(w));
    safeConnect(w, "outputChanged", () => sendWindowUpdate(w));
    safeConnect(w, "stackingOrderChanged", () => sendWindowUpdate(w));
    safeConnect(w, "activeChanged", () => sendWindowUpdate(w));
    safeConnect(w, "closed", () => {
        callDBus(DBUS_SERVICE, DBUS_PATH, DBUS_IFACE, "windowRemoved", String(w.internalId));
    });
}

safeConnect(workspace, "windowAdded", (w) => {
    hookWindow(w);
    if (isTrackable(w)) {
        sendWindowUpdate(w);
    }
});

safeConnect(workspace, "windowRemoved", (w) => {
    if (w && w.internalId) {
        callDBus(DBUS_SERVICE, DBUS_PATH, DBUS_IFACE, "windowRemoved", String(w.internalId));
    }
});

safeConnect(workspace, "windowActivated", syncAll);
safeConnect(workspace, "stackingOrderChanged", syncAll);
safeConnect(workspace, "currentDesktopChanged", syncAll);
safeConnect(workspace, "desktopsChanged", syncAll);
safeConnect(workspace, "currentActivityChanged", syncAll);
safeConnect(workspace, "showingDesktopChanged", syncAll);
safeConnect(workspace, "screensChanged", syncAll);

const initialWindows = workspace.windowList();
for (let i = 0; i < initialWindows.length; i++) {
    hookWindow(initialWindows[i]);
}
syncAll();

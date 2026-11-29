#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$PROJECT_DIR/build"
mkdir -p "$BUILD_DIR"

find_moc() {
    if command -v qtpaths6 >/dev/null 2>&1; then
        local host_bins
        host_bins="$(qtpaths6 --query QT_HOST_BINS 2>/dev/null || true)"
        if [[ -n "$host_bins" && -x "$host_bins/moc" ]]; then
            echo "$host_bins/moc"
            return 0
        fi
    fi
    for candidate in \
        "/usr/lib/qt6/moc" \
        "/usr/lib/qt6/libexec/moc" \
        "/usr/lib64/qt6/libexec/moc" \
        "/usr/libexec/qt6/moc" \
        "$(command -v moc-qt6 2>/dev/null || true)" \
        "$(command -v moc 2>/dev/null || true)"; do
        if [[ -n "$candidate" && -x "$candidate" ]]; then
            echo "$candidate"
            return 0
        fi
    done
    echo "Error: Qt6 moc not found." >&2
    return 1
}

MOC="$(find_moc)"
CXX="${CXX:-g++}"

QT_GUI_VER="$(pkg-config --modversion Qt6Gui)"
QT_PRIVATE_INC=""
for p in \
    "/usr/include/qt6/QtGui/$QT_GUI_VER/QtGui" \
    "/usr/include/x86_64-linux-gnu/qt6/QtGui/$QT_GUI_VER/QtGui" \
    "/usr/include/aarch64-linux-gnu/qt6/QtGui/$QT_GUI_VER/QtGui"; do
    if [[ -d "$p" ]]; then
        QT_PRIVATE_INC="-I$p"
        break
    fi
done

if [[ "${1:-}" == "test" ]]; then
    TEST_FLAGS="$(pkg-config --cflags Qt6Gui Qt6Core)"
    TEST_LIBS="$(pkg-config --libs Qt6Gui Qt6Core)"
    "$MOC" "$PROJECT_DIR/src/SnowEngine.h" -o "$BUILD_DIR/moc_SnowEngine.cpp"
    "$CXX" -O2 -std=c++17 -Wall -Wextra -fPIC $TEST_FLAGS \
        -I"$PROJECT_DIR/src" \
        "$PROJECT_DIR/src/SnowEngine.cpp" \
        "$BUILD_DIR/moc_SnowEngine.cpp" \
        "$PROJECT_DIR/tests/test_snow_engine.cpp" \
        -o "$BUILD_DIR/test_snow_engine" \
        $TEST_LIBS
    exec "$BUILD_DIR/test_snow_engine"
fi

QT_FLAGS="$(pkg-config --cflags Qt6Widgets Qt6DBus Qt6Gui Qt6Core wayland-client) $QT_PRIVATE_INC"
QT_LIBS="$(pkg-config --libs Qt6Widgets Qt6DBus Qt6Gui Qt6Core wayland-client)"

LAYER_FLAGS="$(pkg-config --cflags LayerShellQt 2>/dev/null || echo "-I/usr/include/LayerShellQt")"
LAYER_LIBS="$(pkg-config --libs LayerShellQt 2>/dev/null || echo "-lLayerShellQtInterface")"

# Generate moc files
"$MOC" "$PROJECT_DIR/src/SnowEngine.h" -o "$BUILD_DIR/moc_SnowEngine.cpp"
"$MOC" "$PROJECT_DIR/src/DBusBridge.h" -o "$BUILD_DIR/moc_DBusBridge.cpp"
"$MOC" "$PROJECT_DIR/src/SnowOverlayWindow.h" -o "$BUILD_DIR/moc_SnowOverlayWindow.cpp"
"$MOC" "$PROJECT_DIR/src/SnowmanBuilderOverlay.h" -o "$BUILD_DIR/moc_SnowmanBuilderOverlay.cpp"
"$MOC" "$PROJECT_DIR/src/SnowSettingsDialog.h" -o "$BUILD_DIR/moc_SnowSettingsDialog.cpp"

CXXFLAGS="-O2 -std=c++17 -Wall -Wextra -fPIC $QT_FLAGS $LAYER_FLAGS"
LDFLAGS="$QT_LIBS $LAYER_LIBS"

"$CXX" $CXXFLAGS \
    "$PROJECT_DIR/src/SnowEngine.cpp" \
    "$PROJECT_DIR/src/DBusBridge.cpp" \
    "$PROJECT_DIR/src/SnowOverlayWindow.cpp" \
    "$PROJECT_DIR/src/SnowmanBuilderOverlay.cpp" \
    "$PROJECT_DIR/src/SnowSettingsDialog.cpp" \
    "$PROJECT_DIR/src/main.cpp" \
    "$BUILD_DIR/moc_SnowEngine.cpp" \
    "$BUILD_DIR/moc_DBusBridge.cpp" \
    "$BUILD_DIR/moc_SnowOverlayWindow.cpp" \
    "$BUILD_DIR/moc_SnowmanBuilderOverlay.cpp" \
    "$BUILD_DIR/moc_SnowSettingsDialog.cpp" \
    -o "$BUILD_DIR/desktop-snow" \
    $LDFLAGS

echo "Build succeeded: $BUILD_DIR/desktop-snow"

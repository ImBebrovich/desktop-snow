#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$PROJECT_DIR/build"
mkdir -p "$BUILD_DIR"

MOC="/usr/lib/qt6/moc"
CXX="g++"

QT_GUI_VER="$(pkg-config --modversion Qt6Gui)"
QT_FLAGS="$(pkg-config --cflags Qt6Widgets Qt6DBus Qt6Gui Qt6Core wayland-client) -I/usr/include/qt6/QtGui/$QT_GUI_VER/QtGui"
QT_LIBS="$(pkg-config --libs Qt6Widgets Qt6DBus Qt6Gui Qt6Core wayland-client)"
LAYER_FLAGS="-I/usr/include/LayerShellQt"
LAYER_LIBS="-lLayerShellQtInterface"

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

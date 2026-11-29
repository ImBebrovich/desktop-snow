#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_BIN="$PROJECT_DIR/build/desktop-snow"

if [[ ! -x "$BUILD_BIN" ]]; then
    echo "Binary not found at $BUILD_BIN. Run build.sh first." >&2
    exit 1
fi

mkdir -p "$HOME/.local/bin" "$HOME/.local/share/desktop-snow" "$HOME/.local/share/applications" "$HOME/.config/autostart"
install -m 755 "$BUILD_BIN" "$HOME/.local/bin/desktop-snow"
install -m 644 "$PROJECT_DIR/kwin-tracker.js" "$HOME/.local/share/desktop-snow/kwin-tracker.js"

cat > "$HOME/.local/share/applications/desktop-snow.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Desktop Snow
Name[ru]=Снег на рабочем столе
Comment=Snowflakes falling and accumulating on top of windows
Exec=$HOME/.local/bin/desktop-snow
Icon=weather-snow
Terminal=false
Categories=Utility;Amusement;
EOF

cat > "$HOME/.config/autostart/desktop-snow.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Desktop Snow
Name[ru]=Снег на рабочем столе
Comment=Snowflakes falling and accumulating on top of windows
Exec=$HOME/.local/bin/desktop-snow
Icon=weather-snow
Terminal=false
X-GNOME-Autostart-enabled=true
EOF

echo "Installed to $HOME/.local/bin/desktop-snow"

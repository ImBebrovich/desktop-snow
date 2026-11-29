#!/usr/bin/env bash
set -euo pipefail

# Gracefully stop any running instance before removing files
if command -v desktop-snow >/dev/null 2>&1; then
    desktop-snow --quit 2>/dev/null || true
elif [[ -x "$HOME/.local/bin/desktop-snow" ]]; then
    "$HOME/.local/bin/desktop-snow" --quit 2>/dev/null || true
fi

rm -f "$HOME/.local/bin/desktop-snow"
rm -rf "$HOME/.local/share/desktop-snow"
rm -f "$HOME/.local/share/applications/desktop-snow.desktop"
rm -f "$HOME/.config/autostart/desktop-snow.desktop"

echo "Desktop Snow has been uninstalled."

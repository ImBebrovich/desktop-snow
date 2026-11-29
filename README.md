<div align="center">

# Desktop Snow

**Cozy interactive falling snow overlay for KDE Plasma 6 (Wayland)**

**English** | [Русский](README.ru.md)

[![CI](https://img.shields.io/github/actions/workflow/status/ImBebrovich/desktop-snow/ci.yml?branch=main&style=flat-square&label=CI)](https://github.com/ImBebrovich/desktop-snow/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/ImBebrovich/desktop-snow?style=flat-square)](https://github.com/ImBebrovich/desktop-snow/releases)
[![Qt6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)](https://www.qt.io/)
[![KDE Plasma 6](https://img.shields.io/badge/KDE%20Plasma-6%20Wayland-1D99F3?style=flat-square&logo=kde&logoColor=white)](https://kde.org/plasma-desktop/)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue?style=flat-square)](LICENSE)

Snowflakes drift across your desktop, accumulate into smooth drifts on top of windows, tumble off when you shake a window, and let you roll & drag snowmen across applications.

<br>

![Desktop Snow on KDE Plasma 6 Wayland](docs/preview.png)

</div>

---

## Features

- **Click-through Wayland overlay** — Snow falls over your workspace without blocking mouse clicks, keyboard input, or normal work.
- **Window snow accumulation & Z-order occlusion** — Smooth snowdrifts build along window titlebars and are properly clipped behind foreground windows.
- **Shake-to-shed physics** — Shake any window to slosh the snowdrift by inertia and fracture it into tumbling snow clumps and powder dust that land on lower windows.
- **Wobbly Windows aware** — Automatically detects KWin's *Wobbly Windows* effect and applies damped spring lag compensation so snow stays aligned during elastic drags.
- **Interactive snowmen** — Choose **Слепить снеговика / Build Snowman** from the tray menu, roll 3 snowballs on any window or the desktop (scooping snow from existing drifts!), and drag finished snowmen between windows.
- **Pass-through mode** — Switch between *Accumulate on top of windows* and *Pass through windows* in one click from the system tray.
- **Zero idle overhead** — Automatically skips 60 FPS repaints when paused and motion settles.

## Tray Controls

- **Left-click tray icon** — Pause / resume snowfall.
- **Right-click tray icon** — Toggle snowfall, shake/clear all snow, build or clear snowmen, switch intensity (*Light / Medium / Blizzard*), toggle window pass-through or bottom-of-screen snowdrift, open live snow settings (`0..50,000` flakes, `-60°..+60°` wind angle, `25%..300%` speed, `0%..100%` motion blur), and toggle autostart.

## Build Dependencies

- `qt6-base`, `qt6-wayland`, `layer-shell-qt`, `wayland`, `gcc`, `pkg-config`

<details>
<summary>Install dependencies on Arch / CachyOS / Fedora</summary>

- **Arch / CachyOS:**
  ```bash
  sudo pacman -S --needed qt6-base qt6-wayland layer-shell-qt wayland gcc pkgconf
  ```
- **Fedora:**
  ```bash
  sudo dnf install qt6-qtbase-devel qt6-qtwayland-devel layer-shell-qt-devel wayland-devel gcc-c++ pkgconf
  ```
</details>

## Installation, Testing & Removal

### Build from source

```bash
git clone https://github.com/ImBebrovich/desktop-snow.git
cd desktop-snow
./build.sh
./build.sh test   # optional: run SnowEngine unit tests
./install.sh
```

To uninstall the binary, KWin script, desktop entry, and autostart file:

```bash
./uninstall.sh
```

### Arch Linux / CachyOS (`PKGBUILD`)

An Arch packaging recipe is included in [`packaging/aur/PKGBUILD`](packaging/aur/PKGBUILD):

```bash
cd packaging/aur
makepkg -si
```

## CLI Options & KDE Global Shortcuts

Bind any of these commands to KDE Global Shortcuts for instant keyboard control:

| Flag | Action |
| --- | --- |
| `--passthrough` | Start in pass-through mode (ignore window tops) |
| `--toggle` | Pause / resume the running instance via D-Bus |
| `--clear` | Shake/clear all accumulated snow |
| `--build-snowman` | Launch the interactive snowman builder |
| `--status` | Print JSON status of the running instance |
| `--restart` | Restart the running instance |
| `--quit` | Quit the running instance |
| `-h`, `--help` | Show help message |
| `-v`, `--version` | Show version |

## License

[MIT](LICENSE)

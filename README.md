# Desktop Snow (KDE Plasma 6 Wayland)

Лёгкий интерактивный оверлей со снегопадом для рабочего стола **KDE Plasma 6 (Wayland)**.

## Возможности
- **Снегопад поверх рабочего стола** на базе `LayerShellQt` с полным пропуском кликов и ввода (`Qt::WindowTransparentForInput` + пустой `wl_surface` input region).
- **Накопление снега сверху окон**: отслеживание окон через KWin-скрипт ([kwin-tracker.js](kwin-tracker.js)) с учётом Z-порядка и перекрытий.
- **Реалистичное стряхивание**: если потрясти окно, сугроб по инерции сдвигается, приподнимается, ломается на комки и снежную пыль, которые могут оседать на окнах ниже.
- **Режим «Проходить сквозь окна»**: переключение в меню трея (*Поведение на окнах → Проходить сквозь окна*), чтобы снег свободно падал сквозь окна без накопления.
- **Управление из системного трея и по D-Bus**: пауза/возобновление, интенсивность (*Лёгкий / Средний / Метель*), сугроб внизу экрана, автозапуск.

## Зависимости (Arch / CachyOS)
- `qt6-base`
- `qt6-wayland`
- `layer-shell-qt`
- `wayland`
- `kwin` (KDE Plasma 6 Wayland)
- `gcc` / `pkg-config`

## Сборка и установка
```bash
./build.sh
./install.sh
```

После установки приложение запускается командой `desktop-snow` (или с флагом `--passthrough` для режима прохождения сквозь окна) и добавляется в автозапуск `~/.config/autostart/desktop-snow.desktop`.

## Управление по D-Bus (`org.bebrovich.DesktopSnow`)
```bash
qdbus6 org.bebrovich.DesktopSnow /Snow toggleSnow
qdbus6 org.bebrovich.DesktopSnow /Snow clearSnow
qdbus6 org.bebrovich.DesktopSnow /Snow setPassThroughWindows true
qdbus6 org.bebrovich.DesktopSnow /Snow setIntensity 2   # 0: Light, 1: Medium, 2: Blizzard
qdbus6 org.bebrovich.DesktopSnow /Snow statusJson
```

# KRunner Application Menu

A KRunner plugin that lets you search and activate menu items of the currently focused application directly from KRunner.

![Screenshot](image.png)

Type a query in KRunner to fuzzy-search through the active window's menu bar — items are shown with their full menu path (e.g. `File > New Window`, `View > Split View > New Vertical Split`).

## Features

- Search menu items of the focused application by name
- Fuzzy matching with relevance-based ranking
- Shows full menu path (e.g. `Edit > Find > Find Next`)
- Activates the selected menu item on Enter
- Works on both X11 and Wayland

> **Note:** On Wayland, GTK applications must be run with `GDK_BACKEND=x11` for their menus to be accessible.

## Dependencies

- KDE Plasma 6
- Qt 6 (Core, DBus)
- KDE Frameworks 6 (KRunner, KWindowSystem, KI18n)
- XCB
- CMake, ECM

On Arch Linux:

```
sudo pacman -S cmake extra-cmake-modules qt6-base krunner ki18n kwindowsystem libxcb
```

On Ubuntu/Debian:

```
sudo apt install cmake extra-cmake-modules qt6-base-dev libkf6runner-dev libkf6i18n-dev libkf6windowsystem-dev libxcb1-dev
```

## Build & Install

```sh
make install
```

This will:
1. Build the KRunner plugin and a small helper service
2. Install the plugin to `/usr/lib/qt6/plugins/kf6/krunner/`
3. Enable a systemd user service (`kappmenuview-register`) that ensures applications export their menus over DBus
4. Restart KRunner to load the plugin

## Uninstall

```sh
make uninstall
```

## How It Works

KDE applications only export their menu bars over DBus when `org.kde.kappmenuview` is registered on the session bus. A small helper binary (`kappmenuview-register`) runs as a systemd user service at login to register this name before any applications start.

The KRunner plugin then:
1. Tracks the active window via a KWin script (Wayland) or KWindowSystem (X11)
2. Finds the window's exported menu on DBus
3. Reads the full menu tree via the `com.canonical.dbusmenu` interface
4. Matches your query against menu item labels and paths

## License

GPL-3.0

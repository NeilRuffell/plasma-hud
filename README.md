# Plasma HUD

Unity-style HUD built on KDE Plasma's native Global Menu implementation.

## Compatibility baseline

- Qt/KDE: native menu acquisition and search validated.
- GTK3: native Wayland and XWayland; persistent session activation validated.
- GTK4: exported application menubars; isolated native Wayland tests, live fixture and persistent session fixture validated. XWayland fixture menu/search validated.
- GTK2: not validated.
- Arbitrary local popovers and libadwaita-specific discovery: out of scope.

The GTK4 compositor bridge remains experimental, pinned to KWin 6.7.5. Production packaging and legacy protocol completeness remain outstanding. No application-specific exceptions are permitted.

## Build

```sh
cmake -S . -B build/native
cmake --build build/native -j"$(nproc)"
ctest --test-dir build/native --output-on-failure
```

Requires Qt 6, KDE Frameworks 6, Plasma and LibTaskManager development files. The distinct applet ID avoids replacing the stock widget. See [GTK3](compatibility/gtk3/README.md), [GTK4](compatibility/gtk4/README.md), [compatibility evidence](docs/COMPATIBILITY.md), [upstream provenance](docs/UPSTREAM.md) and [architecture](docs/ARCHITECTURE.md).

The current search interface is a functional test interface. Final HUD appearance and interaction remain reserved for user specification.

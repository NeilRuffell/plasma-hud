# Plasma HUD

Native Unity-style HUD based on KDE Plasma Global Menu. Current stage: standalone Global Menu baseline, not a finished HUD.

Build with `cmake -S . -B build` and `cmake --build build -j"$(nproc)"`. Requires Qt 6, KDE Frameworks 6, Plasma and LibTaskManager development files. Build before installing. The applet uses a distinct plugin ID to avoid replacing the stock widget.

See [upstream provenance](docs/UPSTREAM.md) and [architecture](docs/ARCHITECTURE.md).

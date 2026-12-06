# Validation

## Native baseline — 2026-12-06

- Tested commit: `b4811ab49d5615ab3e0c770ef36308fc086cffda`.
- Environment: Ubuntu 26.10, Plasma 6.7.5, KF6 6.29.0, Wayland, GCC 15.3.0.
- CMake fresh configure and full build: PASS (user-supplied terminal output).
- Produced `build/native/bin/plasma/applets/io.github.neilruffell.plasmahud.so`.
- Runtime panel widget loading and native menu behavior: PASS (user confirmation).
- Search stabilization commit `5eb56abbe29d9d2570800aff822782551c92d038`: compilation and runtime search PASS (user confirmation).
- GTK compatibility, nested-menu coverage and automated regression tests: pending.

The applet has a distinct plugin ID and does not replace the stock applet. For development installation use the CMake install manifest to track installed files. Do not install the previous KRunner prototype.

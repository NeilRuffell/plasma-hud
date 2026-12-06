# GTK compatibility evaluation

Candidate: https://github.com/guiodic/appmenu-gtk-module-wayland at `1e7a12e838e7b6a41d0b64297b575ca953efe24a` (2026-11-30).

The candidate is an external Unity-derived GTK3 module that publishes DBusMenu addresses through KDE's native Wayland protocol or X11 properties. It is not an accepted production dependency: it contains inherited program-name blacklists and must be audited against our no application-specific patches/checks requirement. GTK4 support is not established.

Build the pinned candidate under the ignored `build/compatibility/gtk3/` directory, without system installation or session environment changes. Enable its upstream tests, and exercise the generic `unity-gtk-menu-tester` under native Wayland with the module loaded only for that process. Verify the stock Global Menu and Plasma HUD baseline show the same actions and both execute them. Then verify XWayland, application lifetime and menu state changes. Record results before selecting an integration approach. No individual application source changes.

## Evaluation results — 2026-12-06

- Candidate compiled successfully on Ubuntu 26.10 (GTK 3.24.52, Wayland client 1.26.0), with deprecation warnings.
- CTest session-environment and settings: PASS.
- CTest mnemonics: TIMEOUT at the explicit 30-second test property, including on rerun with `--timeout 120` (which does not override an explicit property). The TAP output reports all ten first-run assertions and the separate real-initial-bus-failure case as passing; the runner's successful completion has not been established.
- Next: isolate runner completion from CTest and test native Wayland menu registration using the generic tester. No system-wide module installation.

# Build-only KWin GTK shell protocol probe

KWin 6.7.5 advertises org_kde_kwin_appmenu_manager version 2, but the actual
session trace contains no gtk_shell1 global. GTK4 therefore cannot deliver its
native Wayland menu metadata to KWin. This is independent of the working
GTK3 exporter and XWayland converter.

The binary plugin API is version-specific. The probe registers the v1
gtk_shell1 protocol and logs metadata from a client's own wl_surface.
It advertises no global menu capability and does not alter window state,
register D-Bus endpoints, invoke actions, or hide menus. Other v1 shell
requests are intentionally unimplemented no-ops; this is not a production
shell implementation and must not be installed in the live compositor.

KWin's Window menu-address setters are protected; do not use access hacks.
Future design must use a supported association mechanism (or a reviewed
upstream compositor change). Verify ownership of client-supplied D-Bus
endpoints before exposing actions; handle surface lifetime, multiple windows,
and conflicts with native KDE menu addresses. Reuse the KDE GMenu converter
rather than introduce app-specific paths or names.

Build with matching KWin development headers:
```sh
sudo apt install kwin-dev libwayland-dev libwayland-bin libdrm-dev
cmake -S compatibility/gtk4/kwin-probe -B build/compatibility/gtk4/kwin-probe
cmake --build build/compatibility/gtk4/kwin-probe -j"$(nproc)"
```

No install rule is provided. Next test in an isolated nested compositor,
not the host session. The extension must be rebuilt against each new KWin
release. GTK shell v1 protocol layout referenced from
https://github.com/GNOME/gtk/blob/main/gdk/wayland/protocol/gtk-shell.xml;
KWin API referenced from https://github.com/KDE/kwin/tree/v6.7.5/src.

## Isolated runtime test

After both fixture and probe build successfully, run `sh compatibility/gtk4/kwin-probe/test-probe.sh`. The harness stages the plugin in a temporary Qt plugin search directory, enables it only in temporary kwinrc, starts KWin with a virtual output and a private runtime directory and D-Bus session, and checks whether GTK sends menu metadata. No installation into the host compositor. Non-menu GTK shell operations remain no-ops, and the probe does not implement actual menu integration.

The original runtime harness loaded the probe but triggered desktop portal activation on its private bus; the KDE and GTK portal backends failed without a display. The revised test bus has no activation directories and the harness refuses to start KWin if unexpected activatable names exist. A whole-session timeout and bounded compositor cleanup were added. Runtime retest pending.

## Verified window association probe

The corrected no-activation bus test passed: GTK4 binds gtk_shell1 v1, associates its own wl_surface, and sends all menu/action paths. The next probe asynchronously compares the unique D-Bus connection's Unix PID with the Wayland client's PID and resolves the actual KWin window UUID through the surface. No scan or guessed endpoint. Strict PID equality intentionally rejects clients with differing peer identities (sandbox/broker compatibility not established); this is an initial provenance check, not a complete production authorization policy. Verification is diagnostic only, not an action execution path. The revised runtime test requires the verified UUID log. Build and runtime validation pending.

## Converter test

Window UUID and process provenance test passed on GTK4 4.24.1 / KWin 6.7.5. Imported unchanged KDE converter source at plasma-workspace v6.7.5 (see third_party/gmenu-dbusmenu-proxy/README.md). The separate test process receives verified endpoints from the isolated compositor log, exports com.canonical.dbusmenu, and a second test process traverses Tools/Nested and sends a clicked event. Fixture counter must increment. Names in the test are fixture assertions only. No production discovery or registration service, no host integration. Converter retains upstream limitations, including section alias handling and partial layout behavior. Build/runtime pending.

## Structured endpoint registry

The previous isolated converter test passed on commit 7afab7b: nested menu conversion and command execution verified. The probe now exports read-only Windows() and Endpoint(uuid) methods at org.kde.KWin /PlasmaHud/GtkMenus, interface io.github.neilruffell.PlasmaHud.GtkMenus1. Lookup uses the live verified surface and exact KWin UUID, rejects ambiguous resources and invalid paths, and invalidates the association on unique D-Bus service loss. The test converter obtains endpoints through this API instead of parsing logs. Closing the fixture must remove its UUID from the registry. Test-only API, not a production authorization mechanism. Converter lifecycle after service loss, multi-window behavior, HUD connection and deployment remain to be implemented; build/runtime pending.

## Multi-window lifecycle test

Registry and single-window converter validation passed on 5a59d25. The isolated supervisor now starts a separate converter worker for each verified UUID, with independent D-Bus connections to avoid mixing shared GMenu subscriptions. Workers expose their ready menu path through D-Bus, exit when endpoint metadata changes or disappears, and are reconciled by the supervisor. The fixture opens two windows in the same process; the test invokes each window's action, closes one through its own converted menu, verifies the other still executes, and checks both workers retire. Polling and worker-per-window design are experimental; production integration must address supervision, resource bounds, stale action races and protocol completeness. Build/runtime pending.

## HUD importer/search integration test

Multi-window lifecycle validation passed on 06ec788: independent actions, removal of each converter and surviving-window execution all verified. Added a separate offscreen Qt test using the actual vendored HUD importer and temporary search widget, using verified worker endpoint naming shared with the converter. It searches the nested GTK4 fixture action, checks its breadcrumb and indexing completion, simulates Enter and requires fixture-side counters in both windows. No changes to the applet UI or deployment. Actual active-task fallback wiring and live deployment are still pending. Build/runtime pending.

## Active-task fallback integration

HUD importer/search test passed on 6067f16 (both windows, breadcrumb, activation, retirement). Plasma 6.7.5 source confirms KWin creates the plasma-window-management object using Window::internalId(), the protocol exposes that UUID and LibTaskManager returns it in WinIdList for the active child task. The applet now prefers the existing native KDE endpoint; only when absent on Wayland does it resolve the single exact active window UUID to a converter worker, asynchronously, using the worker's unique bus owner and validated object path. It discards outdated replies on focus changes and keeps the panel focus guard. A 500 ms retry handles late converter readiness; no worker/service activation is initiated from the applet. The isolated importer test now uses the same resolver. Compile and runtime tests pending; the actual Plasma task model behavior and live compositor installation remain unvalidated. The session-bus naming scheme is experimental and not a complete authorization boundary.

## Actual active-task integration test

The defensive converter build and invalid/disabled command regression passed at 4f88957, as did all prior search and lifetime checks. The new test compiles the actual AppMenuModel, accesses its real LibTaskManager model, requests activation of each verified window UUID, and uses the model's existing search widget to execute the fixture command. Both fixture counters must increment independently. The temporary virtual compositor alone receives KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 so a standalone test client can bind the privileged task protocol. Never use this variable for a normal desktop. No host installation or settings change. This exercises the applet's C++ model, not its QML containment or live panel. The GTK shell receiver still has non-menu request no-ops; deployment is blocked pending further protocol review. New build/runtime pending.

## Explicit live-session trial (experimental)

All actual active-task tests passed on eca0338. `trial-session.sh prepare` installs only the uniquely named module into Qt6's KWin plugin directory, refusing replacement and requiring startup activation to remain false. `start` explicitly loads it through KWin's existing LoadPlugin interface, and starts the converter supervisor in a transient systemd user service. No permission bypass on the host. `stop` stops the service and requires logout/login to retire the compositor module; `remove` after logout/login removes only a byte-matching module. Never use UnloadPlugin while clients may retain protocol resources. The trial is not production deployment and does not persist activation or restart the supervisor automatically. Existing GTK clients may require relaunch. Modern GTK prefers xdg activation, xdg dialog and xdg system bell where available; this version-one receiver still does not implement legacy startup/bell/modal/present requests. Do not leave it enabled for general use. KWin ABI must match exactly. Risk: live binary plugin faults can disrupt the compositor. Save work before trial. The actual applet must be installed separately from build/native. The supervisor is now single-instance on the bus. Trial script and latest build/runtime not yet tested.

## Opt-in persistent session experiment

User confirmed all four live trial checks at 5ee590c: fixture menu, search, actual execution and return to Dolphin. The experimental session service is explicitly enabled for Plasma's systemd Wayland target, follows the compositor service lifetime and has no automatic restart. It uses an installed converter snapshot, checks the module and snapshot hashes and exact KWin version before explicit runtime loading. The KWin plugin remains disabled at startup in kwinrc. Install with session-install.sh install after the matching trial prepare; logout/login to test. Remove with session-install.sh remove and logout/login. The original module is intentionally left installed but disabled; trial-session.sh remove after logout removes a matching module. Legacy GTK shell non-menu semantics, supervisor resource limits, sandboxed clients and real application coverage remain unresolved. Persistent experiment not production-ready. No install or runtime verification yet.

User confirmed persistent session fixture passed after login at 62c08d2. Real application coverage, non-menu legacy protocol semantics and production packaging remain open.

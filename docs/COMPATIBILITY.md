# GTK compatibility evaluation

Candidate: https://github.com/guiodic/appmenu-gtk-module-wayland at `1e7a12e838e7b6a41d0b64297b575ca953efe24a` (2026-11-30).

The candidate is an external Unity-derived GTK3 module that publishes DBusMenu addresses through KDE's native Wayland protocol or X11 properties. It is not an accepted production dependency: it contains inherited program-name blacklists and must be audited against our no application-specific patches/checks requirement. GTK4 support is not established.

Build the pinned candidate under the ignored `build/compatibility/gtk3/` directory, without system installation or session environment changes. Enable its upstream tests, and exercise the generic `unity-gtk-menu-tester` under native Wayland with the module loaded only for that process. Verify the stock Global Menu and Plasma HUD baseline show the same actions and both execute them. Then verify XWayland, application lifetime and menu state changes. Record results before selecting an integration approach. No individual application source changes.

## Evaluation results — 2026-12-06

- Candidate compiled successfully on Ubuntu 26.10 (GTK 3.24.52, Wayland client 1.26.0), with deprecation warnings.
- CTest session-environment and settings: PASS.
- CTest mnemonics: TIMEOUT at the explicit 30-second test property, including on rerun with `--timeout 120` (which does not override an explicit property). The TAP output reports all ten first-run assertions and the separate real-initial-bus-failure case as passing; the runner's successful completion has not been established.
- Next: isolate runner completion from CTest and test native Wayland menu registration using the generic tester. No system-wide module installation.

- Native Wayland interactive tester: menu acquisition PASS (user reports File, Edit and Search appearing after clicking the check-mark toolbar button). The demo creates its GtkMenuBar but does not attach it to the window until this button is clicked; earlier blank-menu runs did not exercise registration. Both the system appmenu module and the candidate were observed loaded in a prior run; their coexistence has not been validated. No system-wide changes to GTK module installation.
- Pending: search result activation, attach/detach lifecycle, XWayland parity, module conflict resolution, and application-independent production integration.

- Search popup separation commit `70c81881e1e603fe1f3cd50a0ec66ab0ba5efa5b`: user confirms search opens and displays menu results in both the GTK Wayland tester and Dolphin. Action execution and lifecycle are not yet confirmed.

- GIMP 3.2.6 native Wayland with candidate module enabled: FAIL — slow startup followed by SIGSEGV; Script-Fu reported broken pipe. Root cause unknown, pending crash backtrace and baseline comparison. Do not adopt the candidate globally until resolved. No application-specific workaround.

- GIMP normal launch succeeds; replacing the stock GTK exporter through GTK_PATH (rather than loading both exporters) also succeeds and exposes menus. Search reported incomplete until manually opening submenus. Crash dump contains repeated GTK frames, consistent with recursive failure; exact function unconfirmed. Generic exporter substitution is the test configuration, not an application-specific workaround.
- Search discovery correction: asynchronously prepare all reachable submenus using AboutToShow, opened, GetLayout and closed; keep the original menu hierarchy intact, coalesce in-flight refreshes, and refresh search on layout/property updates. Requires local build, automated fixture and runtime validation; exporters that expose actions only under unavailable application state cannot be indexed.

- Local validation of `574a98879d2bfb2b843f943240e59bb18face829`: compilation PASS; CTest appstreamtest PASS (0.02 s), hud_lazy_menu PASS (0.11 s); 2/2 tests passed, 0 failures, total 0.13 s. Runtime completeness in real applications and exporter side effects remain unverified.

- Local validation of `68f8ab51a7772b3a15d2a22835da3c622d7256a2`: build and installation PASS; CTest appstreamtest (0.01 s), hud_lazy_menu (0.08 s), hud_search_widget (0.06 s) all PASS, 3/3, total 0.15 s. The search widget regression covers 601 matches in a bounded scrollable view, filtering, menu path display, action activation and removal. Real Plasma popup geometry, focus and interaction still require runtime validation.

- User confirms bounded search interface works better in GIMP. Temporary interface retained only for functional validation; final HUD design deferred to user requirements.
- GTK candidate audit: program-name checks in support.c/blacklist.c and schema, and an application-specific accelerator-label class test in datastructs.c. Tracked patch at compatibility/gtk3/no-application-exceptions.patch removes these from the compiled module and settings, with updated upstream settings test. Build and regression validation pending. Custom nonstandard shortcut labels may no longer report accelerators; menu commands are unchanged by that removal. No permanent installation yet.

- Patched GTK bridge compilation PASS; session-environment (8.54 s) and settings (0.28 s) PASS. All ten mnemonic cases and the separate real initial bus failure case report TAP success, but CTest times out at 30 s. Portal services were activated during the suite; inherited output descriptors or elapsed time may contribute, but the cause is not established. Added a second tracked patch to capture child output in a regular temporary file, log per-phase exit codes and duration, and independently enforce 60-second process deadlines (130-second overall mnemonic budget). No assertion is bypassed. Pending rerun.

- User reports CTest passed after applying test-runner patch `33834df98c2c35596968615a7ad15009ab0f401f`. Full timings and per-phase output not supplied. Next: test the patched single-exporter configuration on native Wayland and XWayland before permanent deployment.

- User reports patched GTK3 exporter works with GIMP under forced XWayland (global menus, search and command execution requested). Added reversible user-local Plasma login deployment using GTK3 ABI-specific module substitution, GTK3_MODULES and private schema path. No distribution package overwrite. Exact patched native Wayland and normal-launch session tests pending; deployment scripts not yet tested locally.

- Persistent session activation FAIL: GIMP launches normally but exposes no global menus. Both terminal and GIMP startup environments contain the configured GTK_PATH, GTK3_MODULES and XDG_DATA_DIRS. Installed binary exists at gtk-path/3.0.0/x86_64-linux/modules/libappmenu-gtk-module.so; adding a modules/ symlink did not resolve the failure. Process mappings show the original distribution exporter and parser, not the replacement. Do not declare session integration complete. Reproduce the previously successful GTK_MODULES-based invocation with the installed copy and inspect actual module mappings; native Wayland with the exact patched build remains pending.

- Installed patched bridge native Wayland activation PASS with explicit GTK_MODULES, GTK_PATH, schema and backend settings. Follow-up isolation: user confirms `GTK3_MODULES= GTK_MODULES=appmenu-gtk-module gimp` works with the inherited session GTK_PATH and XDG_DATA_DIRS, without forcing backend, proxy flag or schema directory. Change managed login script to this verified module activation variable, migrate prior managed GTK3_MODULES entry, preserve unrelated modules, install the flat modules alias used by the successful test, and update shell regression. Root cause of differing module selection despite GTK upstream combining the two variables remains unidentified; GTK2 and automatic launch after session restart remain unvalidated.

- User confirms ordinary GIMP launch after logout/login works with persistent session activation commit `105ab31e8c28dc4b4f6f85bce50f02475f904ad9`. GTK3 deployment accepted for this tested Plasma session; wider application coverage, GTK2 effects, sandboxed applications and uninstall remain unvalidated. Begin GTK4 investigation; no UI redesign.

## GTK4 investigation

GTK4 standard GMenuModel/GAction D-Bus exports verified from GTK source; native Wayland sends GTK shell metadata, X11 uses _GTK_* properties. KWin v6.7.5 tree contains KDE appmenu implementation but no GTK shell implementation located by filename. Added generic GTK4 fixture separating a published menubar from local-only popover model. Build/runtime pending. Reuse converter where practical, avoid application-name/path guessing. No GTK4 production support claimed.

- GTK4 fixture built and launched under native Wayland with GTK 4.24.1+ds-1 on Ubuntu 26.10. User reports no global menus. Fixture printed `Command executions: 1`, confirming a local action executed; external activation not yet tested. Nonfatal GtkGizmo sizing and Gdk presentation timing warnings observed. Next isolate D-Bus menu export and compositor protocol advertisement, then test XWayland. No production changes.

- Native Wayland GTK4 fixture D-Bus export verified: bus tree contains /io/github/neilruffell/HudGtk4Fixture/menus/menubar and window/1; org.gtk.Menus.Start([0]) returns Tools with submenu link (1,0). The exporter supplies the menu independently of Plasma registration. Known fixture endpoints are diagnostic only. Next compare XWayland acquisition and test existing KDE converter; generic native Wayland window-to-endpoint association remains unresolved.

- GTK4 fixture under forced XWayland: user confirms global menus present and search functions. Separate command execution confirmation not supplied. Existing Plasma X11-oriented menu infrastructure is sufficient for this fixture. Native Wayland association remains outstanding.

- Wayland trace confirms KWin advertises org_kde_kwin_appmenu_manager v2, no gtk_shell1 global. Matching kwin-dev 6.7.5 available in Ubuntu repositories. KWin exports binary plugin API and Wayland display/surface interfaces, but Window menu-address setters are protected. Added disabled-by-default build-only GTK shell v1 metadata probe; no live installation, no menu capability, no command invocation or window mutation. Build and nested-compositor test pending. Production protocol integration, endpoint authentication and converter wiring remain unresolved.

- Probe compile PASS reported after adding libdrm-dev and explicitly finding Qt DBus/Widgets (commit 56bc18e). Added isolated virtual compositor harness. Runtime metadata receipt remains pending; no host compositor changes.

- Initial virtual KWin runtime test: plugin listed as loaded. No metadata received before timeout. Private D-Bus session incorrectly inherited standard desktop service activation directories; repeated KDE portal backend aborts and GTK portal display failures caused desktop crash notifications. Shell prompt returned but child service output continued. Do not repeat original harness. Revised harness disables service activation by using an explicit minimal bus configuration, checks activatable names before compositor launch, disables optional portal use, and bounds cleanup and overall test duration. Corrected runtime test remains unvalidated.

- Corrected isolated test PASS: only org.freedesktop.DBus activatable, plugin loaded, GTK4 bound gtk_shell1 v1 and sent surface 32, bus :1.3, menubar and window/application action paths. Shell returned normally. Added next-stage asynchronous endpoint process provenance and actual KWin surface-to-window UUID resolution; no PID-based menu discovery, no action execution. Strict PID equality is a diagnostic constraint; sandbox coverage and full authorization remain pending. New build/runtime test pending.

- Window UUID and endpoint process provenance validation PASS on commit 665d73e; isolated compositor returned normally. Imported pinned KDE GMenu converter sources (no X11 discovery code) and added separate-process integration test consuming verified fixture endpoints, traversing converted nested menus over com.canonical.dbusmenu and checking command counter. Converter build/runtime pending. Production IPC, endpoint lifetime and action authorization, and menu association with the HUD are not implemented yet.

- Native GTK4 Wayland converter end-to-end test PASS on commit `7afab7b13b59b69d9bf9d7c674cd88dd68977eb3`: Tools/Nested/Execute fixture command traversed and command counter verified. Added read-only structured compositor registry keyed by actual window UUID, unique service disappearance invalidation, object path validation, and registry removal assertion after fixture closure. The isolated converter no longer parses compositor logs for endpoint discovery. New build/runtime pending; converter lifetime, HUD integration, multi-window and sandbox behavior, and production protocol/deployment remain unresolved.

- Structured registry PASS on 5a59d25: converted nested command executed and closed fixture removed from registry. New isolated multi-window test uses independent converter workers per verified UUID, no shared D-Bus subscription state between workers, and tests separate action routing, closure and surviving window command execution. Build/runtime pending. No host installation or HUD modifications.

- Multi-window test PASS at 06ec788: both windows from one GTK4 process received independent actions, one closed window's converter retired, surviving window executed again, both converters retired. Added offscreen test linking the actual HUD recursive importer and temporary search widget; checks search results, hierarchy, and fixture-side execution on each window. This is isolated backend integration, not active-task or live desktop integration. Build/runtime pending.

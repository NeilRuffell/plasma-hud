# GTK3 bridge integration

Upstream: https://github.com/guiodic/appmenu-gtk-module-wayland
Pinned revision: `1e7a12e838e7b6a41d0b64297b575ca953efe24a`.

The patch in this directory removes built-in program-name exclusions, configurable
program-name blacklists/whitelists, and the nonstandard application-specific
accelerator-label class check. The exporter uses GTK's public accelerator API.
Custom labels with no GTK accelerator accessor may not export shortcut metadata.

The original upstream checkout remains unchanged. Build a separate patched worktree
under build/compatibility/gtk3. Use the existing KDE module name for GTK_PATH
substitution; never load the original exporter and this exporter simultaneously.

## Build and validate (from repository root)

```sh
base="$PWD/build/compatibility/gtk3"
pin=1e7a12e838e7b6a41d0b64297b575ca953efe24a
git -C "$base/source" worktree add --detach "$base/patched-source" "$pin"
git -C "$base/patched-source" apply --check "$PWD/compatibility/gtk3/no-application-exceptions.patch"
git -C "$base/patched-source" apply "$PWD/compatibility/gtk3/no-application-exceptions.patch"
git -C "$base/patched-source" apply --check "$PWD/compatibility/gtk3/test-runner.patch"
git -C "$base/patched-source" apply "$PWD/compatibility/gtk3/test-runner.patch"
cmake -S "$base/patched-source" -B "$base/patched-build" -DBUILD_TESTS=ON
cmake --build "$base/patched-build" -j"$(nproc)"
ctest --test-dir "$base/patched-build" --output-on-failure
```

The commands above are for first setup. On subsequent builds reuse the existing
patched worktree; do not reapply the patch. CTest's upstream mnemonic runner
previously timed out even though its TAP assertions passed; do not treat a
timeout as success.

## Deployment policy

The patched module has passed automated regression and user-reported XWayland testing. The exact patched build also works under native Wayland with explicit activation. Persistent session activation was subsequently validated by normal application launch after logout/login.

Run from the repository root:

```sh
sh compatibility/gtk3/test-session.sh
sh compatibility/gtk3/install-session.sh
```

Log out and back in. Launch applications normally; no forced backend. The
installer copies the binary to a GTK3 ABI/host-specific module lookup directory
under the user's data directory, using the existing module name. Plasma's
pre-startup script prepends that path, adds the verified GTK_MODULES entry (removing the previous managed GTK3_MODULES entry) and adds
the private schema data directory. Existing search paths and module lists are
preserved. GTK_MODULES also affects GTK2 module lookup; GTK2 compatibility is not validated. No distribution-owned files are modified. Do not enable the upstream
profile/service in parallel or use absolute paths for another exporter.

To disable, remove the managed environment script and log out and back in:

```sh
rm -f "${XDG_CONFIG_HOME:-$HOME/.config}/plasma-workspace/env/plasma-hud-gtk3.sh"
```

The private binary and schema files remain inert without the session path.
A session restart may be necessary to clear inherited user-manager environment;
a reboot clears it. Sandboxed applications and explicitly loaded conflicting
exporters are outside this deployment validation.

HUD visual design and interaction remain reserved for user specification.

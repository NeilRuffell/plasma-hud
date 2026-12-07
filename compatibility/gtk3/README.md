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

No permanent deployment until the patched module passes regression and
Wayland/XWayland runtime tests. Plan to use one GTK exporter selected by GTK's
normal module resolution, scoped to the Plasma session. Do not overwrite
distribution-owned files or enable the upstream profile/service in parallel.

HUD visual design and interaction remain reserved for user specification.

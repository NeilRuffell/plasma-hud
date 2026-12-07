#!/bin/sh
# Run only in a disposable virtual KWin session, never the host compositor.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
base="$repo/build/compatibility/gtk4"
plugin="$base/kwin-probe/libplasmahud_gtk_shell_probe.so"
fixture="$base/menu-fixture"
if [ "${1:-}" != "--private-session" ]; then
    [ -r "$plugin" ] && [ -x "$fixture" ] || {
        echo "Build the probe and GTK4 fixture first." >&2
        exit 1
    }
    tmp=$(mktemp -d)
    trap 'rm -rf "$tmp"' EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    mkdir -m 700 "$tmp/runtime"
    mkdir -p "$tmp/config" "$tmp/data" "$tmp/cache" "$tmp/plugins/kwin/plugins"
    cp "$plugin" "$tmp/plugins/kwin/plugins/plasmahud_gtk_shell_probe.so"
    printf '[Plugins]\nplasmahud_gtk_shell_probeEnabled=true\n' > "$tmp/config/kwinrc"
    # A separate bus and runtime directory prevent collisions with the desktop.
    env -u WAYLAND_DISPLAY -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS \
        -u WAYLAND_SOCKET -u SESSION_MANAGER -u KDE_FULL_SESSION \
        XDG_RUNTIME_DIR="$tmp/runtime" XDG_CONFIG_HOME="$tmp/config" \
        XDG_DATA_HOME="$tmp/data" XDG_CACHE_HOME="$tmp/cache" \
        QT_PLUGIN_PATH="$tmp/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}" \
        dbus-run-session -- sh "$here/test-probe.sh" --private-session "$tmp"
    exit $?
fi
tmp=$2
[ "$XDG_RUNTIME_DIR" = "$tmp/runtime" ] && [ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ]
kwin_wayland --virtual --socket hud-probe --width 800 --height 600 \
    --no-lockscreen --no-global-shortcuts > "$tmp/kwin.log" 2>&1 &
pid=$!
cleanup() {
    kill "$pid" 2>/dev/null || :
    wait "$pid" 2>/dev/null || :
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
i=0
while [ ! -S "$XDG_RUNTIME_DIR/hud-probe" ]; do
    if ! kill -0 "$pid" 2>/dev/null || [ "$i" -ge 100 ]; then
        cat "$tmp/kwin.log"
        echo "FAIL: isolated compositor did not create its socket" >&2
        exit 1
    fi
    i=$((i+1))
    sleep 0.1
done
sleep 2
echo "=== Private compositor plugin state ==="
busctl --user get-property org.kde.KWin /Plugins org.kde.KWin.Plugins LoadedPlugins || :
echo "=== GTK fixture protocol ==="
timeout -k 2s 8s env WAYLAND_DISPLAY=hud-probe GDK_BACKEND=wayland \
    WAYLAND_DEBUG=client "$fixture" > "$tmp/fixture.log" 2>&1 || :
grep -E 'gtk_shell1|gtk_surface1' "$tmp/fixture.log" || :
echo "=== Compositor metadata ==="
grep -F 'plasma-hud GTK shell metadata:' "$tmp/kwin.log" || :
if grep -Fq 'plasma-hud GTK shell metadata:' "$tmp/kwin.log" &&
    grep -Fq '/menus/menubar' "$tmp/kwin.log"; then
    echo "PASS: native GTK4 metadata received on an isolated compositor surface"
else
    echo "FAIL: metadata not received"
    echo "=== Compositor log ==="
    tail -n 100 "$tmp/kwin.log"
    echo "=== Fixture log ==="
    tail -n 60 "$tmp/fixture.log"
    exit 1
fi

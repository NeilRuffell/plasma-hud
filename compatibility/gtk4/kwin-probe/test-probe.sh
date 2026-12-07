#!/bin/sh
# Run only in a disposable virtual KWin session, never the host compositor.
set -eu
ulimit -c 0
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
base="$repo/build/compatibility/gtk4"
plugin="$base/kwin-probe/libplasmahud_gtk_shell_probe.so"
fixture="$base/menu-fixture"
converter="$base/kwin-probe/hud_gtk4_converter_test"
search="$base/kwin-probe/hud_gtk4_search_test"
active="$base/kwin-probe/hud_gtk4_active_task_test"
if [ "${1:-}" != "--private-session" ]; then
    [ -r "$plugin" ] && [ -x "$fixture" ] && [ -x "$converter" ] && [ -x "$search" ] && [ -x "$active" ] || {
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
    # Do not import desktop D-Bus service directories into the test bus.
    # Portal and other desktop-service activation is deliberately unavailable.
    env -u WAYLAND_DISPLAY -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS \
        -u WAYLAND_SOCKET -u SESSION_MANAGER -u KDE_FULL_SESSION \
        -u DBUS_STARTER_ADDRESS -u DBUS_STARTER_BUS_TYPE \
        GTK_USE_PORTAL=0 GIO_USE_VFS=local GSETTINGS_BACKEND=memory \
        XDG_RUNTIME_DIR="$tmp/runtime" XDG_CONFIG_HOME="$tmp/config" \
        XDG_DATA_HOME="$tmp/data" XDG_CACHE_HOME="$tmp/cache" \
        QT_PLUGIN_PATH="$tmp/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}" \
        timeout -k 5s 120s dbus-run-session --config-file="$here/test-bus.conf" -- \
        sh "$here/test-probe.sh" --private-session "$tmp"
    exit $?
fi
tmp=$2
[ "$XDG_RUNTIME_DIR" = "$tmp/runtime" ] && [ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ]
echo "=== Verify test bus has no activatable desktop services ==="
services=$(busctl --user --timeout=3s call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus ListActivatableNames)
printf '%s\n' "$services"
case "$services" in
    'as 1 "org.freedesktop.DBus"'|'as 0') ;;
    *) echo "FAIL: unexpected activatable services; refusing to start KWin" >&2; exit 1 ;;
esac
# Permit the task-model protocol in this disposable compositor only.
# Never set this in the actual Plasma session or its environment.
env KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 kwin_wayland --virtual --socket hud-probe --width 800 --height 600 \
    --no-lockscreen --no-global-shortcuts > "$tmp/kwin.log" 2>&1 &
pid=$!
cleanup() {
    for child in "${fixture_pid:-}" "${converter_pid:-}"; do
        [ -n "$child" ] || continue
        kill "$child" 2>/dev/null || :
    done
    kill "$pid" 2>/dev/null || :
    n=0
    while kill -0 "$pid" 2>/dev/null && [ "$n" -lt 20 ]; do
        n=$((n+1))
        sleep 0.1
    done
    kill -KILL "$pid" 2>/dev/null || :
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
busctl --user --timeout=3s get-property org.kde.KWin /Plugins org.kde.KWin.Plugins LoadedPlugins || :
echo "=== GTK fixture protocol ==="
env HUD_FIXTURE_WINDOWS=2 WAYLAND_DISPLAY=hud-probe GDK_BACKEND=wayland \
    WAYLAND_DEBUG=client "$fixture" > "$tmp/fixture.log" 2>&1 &
fixture_pid=$!
i=0
while ! grep -Fq "plasma-hud GTK verified window:" "$tmp/kwin.log"; do
    if ! kill -0 "$fixture_pid" 2>/dev/null || [ "$i" -ge 80 ]; then break; fi
    i=$((i+1)); sleep 0.1
done
grep -E 'gtk_shell1|gtk_surface1' "$tmp/fixture.log" || :
echo "=== Compositor metadata ==="
grep -F 'plasma-hud GTK shell metadata:' "$tmp/kwin.log" || :
grep -F 'plasma-hud GTK verified window:' "$tmp/kwin.log" || :
if grep -Fq 'plasma-hud GTK shell metadata:' "$tmp/kwin.log" &&
    grep -Eq 'plasma-hud GTK verified window: [0-9a-fA-F-]{36} bus :[0-9.]+ menubar .*/menus/menubar' "$tmp/kwin.log"; then
    echo "PASS: GTK4 metadata received, endpoint process verified, and KWin window resolved"
else
    echo "FAIL: metadata or verified window association missing"
    echo "=== Compositor log ==="
    tail -n 100 "$tmp/kwin.log"
    echo "=== Fixture log ==="
    tail -n 60 "$tmp/fixture.log"
    exit 1
fi

echo "=== Multi-window converter test ==="
i=0
while :; do
    ids=$("$converter" --list)
    if [ "$(printf '%s\n' "$ids" | grep -Ec '^[0-9a-fA-F-]{36}$')" -eq 2 ]; then
        break
    fi
    if [ "$i" -ge 50 ]; then
        echo "FAIL: expected two verified window UUIDs"; exit 1
    fi
    i=$((i+1)); sleep 0.1
done
first=$(printf '%s\n' "$ids" | sed -n '1p')
second=$(printf '%s\n' "$ids" | sed -n '2p')
[ "$first" != "$second" ]
"$converter" --manage > "$tmp/converter.log" 2>&1 &
converter_pid=$!
i=0
while ! "$converter" --path "$first" >/dev/null || ! "$converter" --path "$second" >/dev/null; do
    if ! kill -0 "$converter_pid" 2>/dev/null || [ "$i" -ge 50 ]; then
        cat "$tmp/converter.log"
        echo "FAIL: workers did not become ready"; exit 1
    fi
    i=$((i+1)); sleep 0.1
done
echo "=== Invalid and disabled action test ==="
"$converter" --negative "$first"
"$converter" --negative "$second"
sleep 0.5
if grep -Eq 'Window [12]: Command executions: [1-9]' "$tmp/fixture.log"; then
    echo "FAIL: invalid or disabled action executed"; exit 1
fi
echo "PASS: invalid and disabled action requests did not execute"
echo "=== HUD recursive search test ==="
QT_QPA_PLATFORM=offscreen "$search" "$first"
QT_QPA_PLATFORM=offscreen "$search" "$second"
i=0
while ! grep -Fxq 'Window 1: Command executions: 1' "$tmp/fixture.log" ||
      ! grep -Fxq 'Window 2: Command executions: 1' "$tmp/fixture.log"; do
    if [ "$i" -ge 40 ]; then
        cat "$tmp/converter.log"; tail -n 30 "$tmp/fixture.log"
        echo "FAIL: commands were not routed independently"; exit 1
    fi
    i=$((i+1)); sleep 0.1
done
echo "PASS: HUD search executed independent commands in two GTK4 windows"

echo "=== Actual active-task model test ==="
if ! env WAYLAND_DISPLAY=hud-probe QT_QPA_PLATFORM=wayland "$active" "$first" "$second"; then
    cat "$tmp/converter.log"
    tail -n 80 "$tmp/kwin.log"
    exit 1
fi
i=0
while ! grep -Fxq 'Window 1: Command executions: 2' "$tmp/fixture.log" ||
      ! grep -Fxq 'Window 2: Command executions: 2' "$tmp/fixture.log"; do
    if [ "$i" -ge 40 ]; then
        tail -n 40 "$tmp/fixture.log"
        echo "FAIL: active-task commands were not independently executed"; exit 1
    fi
    i=$((i+1)); sleep 0.1
done
echo "PASS: actual active-task selection routed commands to both GTK4 windows"

echo "=== Converter lifetime test ==="
"$converter" --close "$first"
i=0
while :; do
    remaining=$("$converter" --list)
    if [ "$remaining" = "$second" ] && ! "$converter" --path "$first" >/dev/null; then
        break
    fi
    if [ "$i" -ge 40 ]; then
        cat "$tmp/converter.log"
        echo "FAIL: closed window or converter remained registered"; exit 1
    fi
    i=$((i+1)); sleep 0.1
done
"$converter" --verify "$second"
i=0
while ! grep -Eq '^Window [12]: Command executions: 3$' "$tmp/fixture.log"; do
    if [ "$i" -ge 40 ]; then
        echo "FAIL: surviving window command not executed"; exit 1
    fi
    i=$((i+1)); sleep 0.1
done
echo "PASS: closed window converter retired; surviving converter still functional"
"$converter" --close "$second"
i=0
while :; do
    remaining=$("$converter" --list)
    if [ -z "$remaining" ] && ! "$converter" --path "$second" >/dev/null; then
        echo "PASS: all window converters retired"
        break
    fi
    if [ "$i" -ge 40 ]; then
        cat "$tmp/converter.log"
        echo "FAIL: final converter remained registered"; exit 1
    fi
    i=$((i+1)); sleep 0.1
done

#!/bin/sh
# Explicit opt-in installation; no KWin configuration change.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
build="$repo/build/compatibility/gtk4/kwin-probe"
root="$HOME/.local/share/plasma-hud/gtk4-session"
config="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
unit=plasma-hud-gtk4-session.service
fail() { printf 'FAIL: %s\n' "$*" >&2; exit 1; }
[ "$(id -u)" != 0 ] || fail "Run as desktop user."
case "${1:-}" in
    install)
        [ "${XDG_SESSION_TYPE:-}" = wayland ] || fail "Requires Plasma Wayland."
        [ "$(systemctl --user show -p LoadState --value plasma-workspace-wayland.target)" = loaded ] || fail "Plasma systemd Wayland target unavailable."
        [ "$(kreadconfig6 --file kwinrc --group Plugins --key plasmahud_gtk_shell_probeEnabled --default false)" = false ] || fail "Disable KWin startup loading first."
        [ -x "$build/hud_gtk4_converter_test" ] || fail "Converter not built."
        if command -v qtpaths6 >/dev/null 2>&1; then
            dir=$(qtpaths6 --plugin-dir)
        else
            dir=$(/usr/lib/qt6/bin/qtpaths --plugin-dir)
        fi
        plugin="$dir/kwin/plugins/plasmahud_gtk_shell_probe.so"
        cmp -s "$plugin" "$build/libplasmahud_gtk_shell_probe.so" || fail "Run the matching trial-session.sh prepare first."
        [ ! -e "$root" ] && [ ! -L "$root" ] || fail "Snapshot already exists; remove it explicitly before reinstalling."
        [ ! -e "$config/$unit" ] && [ ! -L "$config/$unit" ] || fail "Unit already exists; refusing replacement."
        mkdir -p "$config" "$(dirname -- "$root")"
        mkdir -m 700 "$root"
        install -m 0755 "$here/session-run.sh" "$root/run.sh"
        install -m 0755 "$build/hud_gtk4_converter_test" "$root/converter"
        sha256sum "$plugin" "$root/converter" "$root/run.sh" > "$root/SHA256SUMS"
        install -m 0644 "$here/$unit" "$config/$unit"
        systemctl --user daemon-reload
        systemctl --user enable "$unit"
        # Current session may still be running the transient trial supervisor.
        # No automatic service start until the next Wayland login.
        systemctl --user stop plasma-hud-gtk4-trial.service || :
        echo "PASS: experimental session service enabled for next Wayland login."
        ;;
    remove)
        [ -f "$config/$unit" ] && cmp -s "$config/$unit" "$here/$unit" || fail "Unknown or missing unit; refusing removal."
        systemctl --user disable --now "$unit"
        rm -- "$config/$unit"
        systemctl --user daemon-reload
        if [ -d "$root" ] && [ ! -L "$root" ]; then
            rm -f -- "$root/run.sh" "$root/converter" "$root/SHA256SUMS"
            rmdir "$root"
        fi
        echo "PASS: session service disabled and snapshot removed. Log out/in to retire the loaded module."
        ;;
    *)
        echo "Usage: sh $0 install|remove" >&2; exit 64 ;;
esac

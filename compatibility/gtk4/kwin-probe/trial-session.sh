#!/bin/sh
# Explicit, experimental live trial. Never enable at session startup.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../../.." && pwd)
build="$repo/build/compatibility/gtk4/kwin-probe"
plugin_id=plasmahud_gtk_shell_probe
plugin="$build/libplasmahud_gtk_shell_probe.so"
converter="$build/hud_gtk4_converter_test"
unit=plasma-hud-gtk4-trial.service

fail() { printf 'FAIL: %s\n' "$*" >&2; exit 1; }
check_session() {
    [ "$(id -u)" != 0 ] || fail "Run as the desktop user, not root."
    [ "$XDG_SESSION_TYPE" = wayland ] || fail "Requires a Plasma Wayland session."
    [ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ] || fail "No session bus."
    [ "${KWIN_WAYLAND_NO_PERMISSION_CHECKS:-0}" != 1 ] || fail "Do not disable Wayland permissions."
    busctl --user --timeout=3s get-property org.kde.KWin /Plugins org.kde.KWin.Plugins LoadedPlugins >/dev/null
}
plugin_dir() {
    if command -v qtpaths6 >/dev/null 2>&1; then
        qtpaths6 --plugin-dir
    elif [ -x /usr/lib/qt6/bin/qtpaths ]; then
        /usr/lib/qt6/bin/qtpaths --plugin-dir
    else
        fail "Qt 6 qtpaths executable not found."
    fi
}
check_disabled() {
    enabled=$(kreadconfig6 --file kwinrc --group Plugins --key "${plugin_id}Enabled" --default false)
    [ "$enabled" = false ] || fail "Plugin must be disabled at session startup."
}
case "${1:-}" in
    prepare)
        check_session
        check_disabled
        [ -r "$plugin" ] && [ -x "$converter" ] || fail "Build the isolated test targets first."
        version=$(kwin_wayland --version)
        case "$version" in
            *" 6.7.5") ;;
            *) fail "This experimental module is built for KWin 6.7.5 only: $version" ;;
        esac
        dir=$(plugin_dir)/kwin/plugins
        [ -d "$dir" ] || fail "KWin plugin directory does not exist: $dir"
        dest="$dir/$plugin_id.so"
        if [ -e "$dest" ] || [ -L "$dest" ]; then
            [ ! -L "$dest" ] && cmp -s "$plugin" "$dest" || fail "Refusing to replace existing plugin: $dest"
        else
            sudo install -m 0644 "$plugin" "$dest"
        fi
        busctl --user --timeout=3s get-property org.kde.KWin /Plugins org.kde.KWin.Plugins AvailablePlugins |
            grep -F "\"$plugin_id\"" || fail "KWin did not discover the installed plugin."
        echo "PASS: trial plugin available, startup activation remains disabled."
        ;;
    start)
        check_session
        check_disabled
        [ -x "$converter" ] || fail "Build the converter first."
        dir=$(plugin_dir)/kwin/plugins
        cmp -s "$plugin" "$dir/$plugin_id.so" || fail "Installed trial plugin differs from the build."
        # Start the manager in a transient cgroup, with no automatic restart.
        # Loading a module into KWin is explicit and is not persisted in kwinrc.
        systemctl --user is-active --quiet "$unit" && fail "Trial converter already running."
        loaded=$(busctl --user --timeout=3s get-property org.kde.KWin /Plugins org.kde.KWin.Plugins LoadedPlugins)
        case "$loaded" in
            *\""$plugin_id"\"*) ;;
            *)
                result=$(busctl --user --timeout=5s call org.kde.KWin /Plugins org.kde.KWin.Plugins LoadPlugin s "$plugin_id")
                [ "$result" = "b true" ] || fail "KWin refused to load the trial plugin: $result"
                ;;
        esac
        busctl --user --timeout=3s call org.kde.KWin /PlasmaHud/GtkMenus io.github.neilruffell.PlasmaHud.GtkMenus1 Windows
        systemd-run --user --unit="$unit" --collect --property=KillMode=control-group --property=Restart=no \
            --setenv="DBUS_SESSION_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS" "$converter" --manage
        echo "PASS: trial loaded; open a new GTK4 fixture window."
        ;;
    stop)
        systemctl --user stop "$unit" || :
        echo "Converter stopped. Log out and back in to retire the loaded KWin module."
        echo "Do not unload the module while GTK clients may still hold its protocol objects."
        ;;
    remove)
        check_session
        check_disabled
        loaded=$(busctl --user --timeout=3s get-property org.kde.KWin /Plugins org.kde.KWin.Plugins LoadedPlugins)
        case "$loaded" in
            *\""$plugin_id"\"*) fail "Stop the converter and log out/in before removing the module." ;;
        esac
        dest="$(plugin_dir)/kwin/plugins/$plugin_id.so"
        if [ -e "$dest" ] || [ -L "$dest" ]; then
            [ ! -L "$dest" ] && cmp -s "$plugin" "$dest" || fail "Refusing to remove unknown plugin: $dest"
            sudo rm -- "$dest"
        fi
        echo "PASS: trial module removed."
        ;;
    *)
        echo "Usage: sh $0 prepare|start|stop|remove" >&2
        exit 64
        ;;
esac

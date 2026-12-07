#!/bin/sh
# Installed stable snapshot, not a mutable checkout.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
id=plasmahud_gtk_shell_probe
fail() { printf 'GTK4 session: %s\n' "$*" >&2; exit 1; }
[ "$(id -u)" != 0 ] || fail "Refusing root."
[ "${KWIN_WAYLAND_NO_PERMISSION_CHECKS:-0}" != 1 ] || fail "Permission bypass forbidden."
[ "$(kreadconfig6 --file kwinrc --group Plugins --key "${id}Enabled" --default false)" = false ] || fail "KWin startup loading must remain disabled."
version=$(kwin_wayland --version)
case "$version" in
    *" 6.7.5") ;;
    *) fail "Unsupported KWin version: $version" ;;
esac
sha256sum --check --strict "$root/SHA256SUMS" || fail "Installed snapshot or module changed."
# Bounded readiness check; never start or restart KWin.
i=0
while ! busctl --user --timeout=2s get-property org.kde.KWin /Plugins org.kde.KWin.Plugins LoadedPlugins >/dev/null 2>&1; do
    [ "$i" -lt 15 ] || fail "KWin unavailable."
    i=$((i+1)); sleep 1
done
loaded=$(busctl --user --timeout=3s get-property org.kde.KWin /Plugins org.kde.KWin.Plugins LoadedPlugins)
case "$loaded" in
    *\""$id"\"*) ;;
    *)
        result=$(busctl --user --timeout=5s call org.kde.KWin /Plugins org.kde.KWin.Plugins LoadPlugin s "$id")
        [ "$result" = "b true" ] || fail "KWin rejected module: $result"
        ;;
esac
busctl --user --timeout=3s call org.kde.KWin /PlasmaHud/GtkMenus io.github.neilruffell.PlasmaHud.GtkMenus1 Windows
exec "$root/converter" --manage

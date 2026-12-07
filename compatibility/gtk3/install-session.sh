#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../.." && pwd)
build="$repo/build/compatibility/gtk3/patched-build"
root="${XDG_DATA_HOME:-$HOME/.local/share}/plasma-hud/gtk3"
envdir="${XDG_CONFIG_HOME:-$HOME/.config}/plasma-workspace/env"
envfile="$envdir/plasma-hud-gtk3.sh"
version=$(pkg-config --variable=gtk_binary_version gtk+-3.0)
host=$(pkg-config --variable=gtk_host gtk+-3.0)
case "$version/$host" in
    /*|*/|*..*|*[!a-zA-Z0-9_./-]*) echo "Invalid GTK module ABI path" >&2; exit 1 ;;
esac
[ -n "$version" ] && [ -n "$host" ]
[ -r "$build/libappmenu-gtk-module-wayland.so" ]
[ -r "$build/schemas/org.appmenu.gtk-module.wayland.gschema.xml" ]
if [ -e "$envfile" ] && ! grep -qx '# Plasma HUD managed GTK3 environment' "$envfile"; then
    echo "Refusing to replace an unmanaged environment script: $envfile" >&2
    exit 1
fi
# A differently named exporter or absolute module path bypasses the substitution.
case "${GTK_MODULES:-}:${GTK3_MODULES:-}" in
    *appmenu-gtk-module-wayland*|*/*appmenu-gtk-module.so*)
        echo "Remove the previous explicit appmenu exporter from session configuration before installing." >&2
        exit 1 ;;
esac
modules="$root/gtk-path/$version/$host/modules"
schemas="$root/glib-2.0/schemas"
install -d "$modules" "$schemas" "$envdir" "$root/gtk-path/modules"
install -m 755 "$build/libappmenu-gtk-module-wayland.so" "$modules/libappmenu-gtk-module.so"
ln -sfn "../$version/$host/modules/libappmenu-gtk-module.so" "$root/gtk-path/modules/libappmenu-gtk-module.so"
install -m 644 "$build/schemas/org.appmenu.gtk-module.wayland.gschema.xml" "$schemas/"
glib-compile-schemas --strict "$schemas"
install -m 644 "$here/plasma-hud-gtk3.sh" "$envfile"
printf '%s\n' "Installed GTK3 exporter: $modules/libappmenu-gtk-module.so" "Plasma login environment: $envfile" "Log out and back in. Launch applications normally."

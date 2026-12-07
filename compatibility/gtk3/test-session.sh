#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
export XDG_DATA_HOME="$temp"
root="$temp/plasma-hud/gtk3"
mkdir -p "$root/gtk-path" "$root/glib-2.0/schemas"
touch "$root/glib-2.0/schemas/gschemas.compiled"
export GTK_PATH=/example/gtk
export GTK3_MODULES=appmenu-gtk-module:other-module
export XDG_DATA_DIRS=/example/share
export GTK_MODULES=unrelated-module
. "$here/plasma-hud-gtk3.sh"
. "$here/plasma-hud-gtk3.sh"
[ "$GTK_PATH" = "$root/gtk-path:/example/gtk" ]
[ "$GTK3_MODULES" = "other-module" ]
[ "$GTK_MODULES" = "appmenu-gtk-module:unrelated-module" ]
[ "$XDG_DATA_DIRS" = "$root:/example/share" ]
unset XDG_DATA_DIRS GTK_PATH GTK3_MODULES GTK_MODULES
. "$here/plasma-hud-gtk3.sh"
[ "$XDG_DATA_DIRS" = "$root:/usr/local/share:/usr/share" ]
[ "$GTK_PATH" = "$root/gtk-path" ]
[ -z "$GTK3_MODULES" ]
[ "$GTK_MODULES" = appmenu-gtk-module ]
echo "Plasma GTK3 environment checks passed"

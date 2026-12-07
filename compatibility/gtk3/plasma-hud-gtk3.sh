# Plasma HUD managed GTK3 environment
# Sourced by Plasma before launching the session. POSIX shell.
_hud_root="${XDG_DATA_HOME:-$HOME/.local/share}/plasma-hud/gtk3"
if [ -f "$_hud_root/glib-2.0/schemas/gschemas.compiled" ] && [ -d "$_hud_root/gtk-path" ]; then
    case ":${GTK_PATH:-}:" in
        *":$_hud_root/gtk-path:"*) ;;
        *) export GTK_PATH="$_hud_root/gtk-path${GTK_PATH:+:$GTK_PATH}" ;;
    esac
    case ":${GTK3_MODULES:-}:" in
        *:appmenu-gtk-module:*) ;;
        *) export GTK3_MODULES="appmenu-gtk-module${GTK3_MODULES:+:$GTK3_MODULES}" ;;
    esac
    case ":${XDG_DATA_DIRS:-}:" in
        *":$_hud_root:"*) ;;
        *) export XDG_DATA_DIRS="$_hud_root:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}" ;;
    esac
fi
unset _hud_root

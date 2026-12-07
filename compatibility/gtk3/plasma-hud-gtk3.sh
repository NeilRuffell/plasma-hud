# Plasma HUD managed GTK3 environment
# Sourced by Plasma before launching the session. POSIX shell.
_hud_root="${XDG_DATA_HOME:-$HOME/.local/share}/plasma-hud/gtk3"
if [ -f "$_hud_root/glib-2.0/schemas/gschemas.compiled" ] && [ -d "$_hud_root/gtk-path" ]; then
    case ":${GTK_PATH:-}:" in
        *":$_hud_root/gtk-path:"*) ;;
        *) export GTK_PATH="$_hud_root/gtk-path${GTK_PATH:+:$GTK_PATH}" ;;
    esac
    # Migrate the old managed entry while preserving other GTK3 modules.
    _hud_old_ifs=$IFS
    IFS=:
    _hud_gtk3=
    for _hud_module in ${GTK3_MODULES:-}; do
        [ "$_hud_module" = appmenu-gtk-module ] && continue
        [ -n "$_hud_module" ] || continue
        _hud_gtk3="${_hud_gtk3:+$_hud_gtk3:}$_hud_module"
    done
    IFS=$_hud_old_ifs
    export GTK3_MODULES="$_hud_gtk3"
    unset _hud_old_ifs _hud_module _hud_gtk3
    case ":${GTK_MODULES:-}:" in
        *:appmenu-gtk-module:*) ;;
        *) export GTK_MODULES="appmenu-gtk-module${GTK_MODULES:+:$GTK_MODULES}" ;;
    esac
    case ":${XDG_DATA_DIRS:-}:" in
        *":$_hud_root:"*) ;;
        *) export XDG_DATA_DIRS="$_hud_root:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}" ;;
    esac
fi
unset _hud_root

# GTK4 local menu model probe

Calculator's AT-SPI diagnostic completed with zero errors: zero menu-role
nodes with its menu closed, one menu-role node when open. That does not
establish that all actions are absent from accessibility; it establishes that
the tested closed menu cannot be indexed through menu roles.

GTK4's public APIs expose widget children and the menu-model properties of
GtkMenuButton, GtkPopoverMenu and GtkPopoverMenuBar. A read-only in-process
probe walks existing toplevel widgets, finds readable GMenuModel-valued
menu-model properties, and traverses section/submenu links. It does not
open menus, alter the app's models, register a new menubar, execute actions,
or read document text. The selected application's menu labels and action
identifiers are printed. No application names occur in the probe.

Build with the already installed GTK4 development dependencies:
```sh
mkdir -p build/compatibility/gtk4
cc -Wall -Wextra -shared -fPIC compatibility/gtk4/local-menu-probe.c $(pkg-config --cflags --libs gtk4) -ldl -o build/compatibility/gtk4/local-menu-probe.so
```

Close the selected test application before relaunching it. Explicitly opt in
for that one test process using LD_PRELOAD; do not export it into the session.
The interposed g_application_run schedules a single three-second snapshot.
No popup interaction is required. This technique only validates discovery
for a newly launched dynamically linked GTK4 GApplication. It does not
establish support for arbitrary custom popovers, actions scoped to widget
ancestors, static builds, sandboxed applications, or already-running processes.
It is not a production deployment proposal.

References:
- https://docs.gtk.org/gtk4/method.MenuButton.get_menu_model.html
- https://docs.gtk.org/gtk4/method.PopoverMenu.get_menu_model.html
- https://docs.gtk.org/gtk4/method.PopoverMenuBar.get_menu_model.html
- https://docs.gtk.org/gtk4/method.Widget.get_first_child.html
- https://docs.gtk.org/gtk4/type_func.Window.get_toplevels.html

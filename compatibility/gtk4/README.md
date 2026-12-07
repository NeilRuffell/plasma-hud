# GTK4 protocol investigation

GTK4 no longer supports the GTK3 widget-class module approach. Its standard
GtkApplication menubar API accepts a GMenuModel and the D-Bus implementation
exports that model and application-window action groups. The Wayland
implementation passes menu/action object paths to GDK's gtk-shell protocol.
X11 publishes _GTK_* properties.

References:
- https://docs.gtk.org/gtk4/method.Application.set_menubar.html
- https://github.com/GNOME/gtk/blob/main/gtk/gtkapplication-dbus.c
- https://github.com/GNOME/gtk/blob/main/gtk/gtkapplication-wayland.c
- https://github.com/GNOME/gtk/blob/main/gtk/gtkapplication-x11.c
- https://github.com/GNOME/gtk/blob/main/gdk/wayland/protocol/gtk-shell.xml
- https://github.com/KDE/kwin/tree/v6.7.5/src/wayland
- https://mail.gnome.org/archives/gtk-devel-list/2018-June/msg00005.html

KWin v6.7.5 source tree inspection located its KDE appmenu server but no
gtk-shell implementation by filename. Confirm advertised globals in the
actual session rather than assuming support. Reuse the existing KDE
gmenu-dbusmenu-proxy converter if its interfaces and licensing fit; its
original window discovery is X11-oriented. Do not guess menu object paths
or match application names in production.

## Fixture

Build from repository root:
```sh
mkdir -p build/compatibility/gtk4
cc -Wall -Wextra compatibility/gtk4/menu-fixture.c \
  $(pkg-config --cflags --libs gtk4) \
  -o build/compatibility/gtk4/menu-fixture
GDK_BACKEND=wayland build/compatibility/gtk4/menu-fixture
```

The fixture explicitly supplies a standard application menubar with nested
command and a separate local-only popover. The latter's menu model is not
registered as the application menubar. Its action is still a window GAction;
action IDs alone cannot reconstruct UI labels and hierarchy. The displayed
counter records successful activation.

Inspect exported D-Bus interfaces while the fixture is running using a second
terminal:

```sh
busctl --user tree io.github.neilruffell.HudGtk4Fixture --no-pager
gdbus call --session --dest io.github.neilruffell.HudGtk4Fixture \
  --object-path /io/github/neilruffell/HudGtk4Fixture/menus/menubar \
  --method org.gtk.Menus.Start '[0]'
```

The above known fixture ID/path is for testing only, not a production
discovery strategy. Close the fixture before repeating with GDK_BACKEND=x11.
Check global menu, search and the counter. GTK4 local popovers and applications
with no exported menu model may require a separate generic accessibility
provider, with separate semantics; no universal coverage established.

Native GTK4 exported-menubar support has passed live fixture and persistent login validation on KWin 6.7.5. See kwin-probe/README.md. Real application coverage remains under investigation.

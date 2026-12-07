# Generic accessibility investigation

The persistent GTK4 exported-menu provider passed the synthetic fixture but
the user reports neither GNOME Text Editor nor GNOME Calculator displays global
menus. This does not by itself establish which interfaces their installed
versions export. Upstream GNOME Text Editor main src/editor-window.ui uses a
GtkMenuButton bound to primary_menu_model. GtkPopoverMenu documents accessible
menu/menu-item roles. Local menu models are not automatically exported by
GtkApplication's application-menubar mechanism.

The diagnostic uses the existing AT-SPI API and a user-selected process ID.
It compares the accessible menu nodes and action names before and after a user
opens the menu. PID selection is strictly a test input, not a production
window association mechanism. It never invokes actions or retrieves document
text. No application-name conditions, application modifications, accessibility
configuration changes, or HUD changes.

Use a blank test document if inspecting a text editor. Output may include
menu labels from the selected application. Run under a shell timeout.

References:
- https://github.com/GNOME/gnome-text-editor/blob/main/src/editor-window.ui
- https://docs.gtk.org/gtk4/class.PopoverMenu.html
- https://docs.gtk.org/atspi2/class.Accessible.html

If closed menus are not exposed, AT-SPI alone does not provide a complete
pre-opening menu index. Do not silently generate guessed command labels from
action IDs or claim universal coverage. Investigate generic toolkit-level
export alternatives before selecting the next production architecture.

# Architecture and development gates

1. Compile standalone stock-derived applet against installed Plasma 6.7.5.
2. Verify behavior alongside stock Global Menu. Validate GTK protocol and toolkit-level integration without application-specific patches.
3. Refactor existing search into shared results, safe action lifetime and nested menu coverage.
4. Add native HUD presentation and shortcut.
5. Add regression tests and packaging.

Reuse KDE TaskManager, native DBusMenuImporter and QAction activation. Do not add a duplicate registrar or PID-based menu scanning. GTK integration is not yet implemented or validated.

# KDE GMenu converter

Unmodified converter sources from KDE plasma-workspace cc1ab7963f94a9b76836412855caed6b94066188 (v6.7.5), gmenu-dbusmenu-proxy/. Copyright and SPDX headers retained. X11 discovery and session settings code not imported. The existing sibling libdbusmenuqt supplies D-Bus types. LGPL-2.1-or-later license included. Source: https://github.com/KDE/plasma-workspace/tree/cc1ab7963f94a9b76836412855caed6b94066188/gmenu-dbusmenu-proxy.

Local changes after import: coalesce pending subscriptions, complete empty and failed subscription responses, avoid duplicate sections, reject out-of-range action indexes and menu deltas, update all references to an action, and reject disabled/hidden/submenu activation. These are generic protocol fixes, not application exceptions. This is not a comprehensive untrusted-input or stale-action audit.

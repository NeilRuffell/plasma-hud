#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only diagnostic: inspect menu-related accessibility objects in one
explicitly selected process. Never activate actions or read document text."""
import argparse
import sys
import time

import gi
gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib

MENU_ROLES = {
    Atspi.Role.MENU, Atspi.Role.MENU_BAR, Atspi.Role.MENU_ITEM,
    Atspi.Role.CHECK_MENU_ITEM, Atspi.Role.RADIO_MENU_ITEM,
    Atspi.Role.POPUP_MENU,
}
BUTTON_ROLES = {Atspi.Role.PUSH_BUTTON, Atspi.Role.TOGGLE_BUTTON}
MAX_NODES = 1500
MAX_DEPTH = 24

def children(node):
    for index in range(min(max(0, node.get_child_count()), MAX_NODES)):
        child = node.get_child_at_index(index)
        if child is not None:
            yield child

def snapshot(pid):
    desktop = Atspi.get_desktop(0)
    targets = []
    for app in children(desktop):
        try:
            if app.get_process_id() == pid:
                targets.append(app)
        except GLib.Error:
            continue
    if len(targets) != 1:
        print("Target accessibility applications:", len(targets), flush=True)
        return False
    count = 0
    errors = 0
    menus = 0
    stack = [(targets[0], 0, False)]
    while stack and count < MAX_NODES:
        node, depth, inside_menu = stack.pop()
        count += 1
        try:
            role = node.get_role()
            menu = role in MENU_ROLES
            if menu:
                menus += 1
            if menu or (inside_menu and role in BUTTON_ROLES) or role in BUTTON_ROLES:
                state = node.get_state_set()
                action = node.get_action_iface()
                actions = [] if action is None else [
                    action.get_action_name(i)
                    for i in range(min(16, max(0, action.get_n_actions())))
                ]
                # Do not report arbitrary toolbar/control labels; only menu
                # nodes and potential expanders. No document content queried.
                if menu or inside_menu or state.contains(Atspi.StateType.EXPANDABLE):
                    print("  " * depth + repr(node.get_name()) + " | " +
                          node.get_role_name() +
                          " | visible=" + str(state.contains(Atspi.StateType.VISIBLE)) +
                          " showing=" + str(state.contains(Atspi.StateType.SHOWING)) +
                          " enabled=" + str(state.contains(Atspi.StateType.ENABLED)) +
                          " actions=" + repr(actions), flush=True)
            if depth < MAX_DEPTH:
                stack.extend((child, depth + 1, inside_menu or menu)
                             for child in reversed(list(children(node))))
        except GLib.Error:
            errors += 1
    print(f"Nodes={count} menu-role nodes={menus} errors={errors} "
          f"truncated={bool(stack)}", flush=True)
    return True

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pid", type=int)
    args = parser.parse_args()
    if args.pid <= 0:
        parser.error("PID must be positive")
    Atspi.init()
    Atspi.set_timeout(1000, 1000)
    print("Close any menus in the target application. Snapshot in 4 seconds.", flush=True)
    time.sleep(4)
    print("=== CLOSED ===", flush=True)
    if not snapshot(args.pid):
        return 1
    print("Open its primary menu now. Snapshot in 7 seconds.", flush=True)
    time.sleep(7)
    print("=== OPEN ===", flush=True)
    return 0 if snapshot(args.pid) else 1

if __name__ == "__main__":
    sys.exit(main())

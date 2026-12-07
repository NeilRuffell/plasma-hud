// SPDX-License-Identifier: GPL-2.0-or-later
// Read-only, explicitly opted-in GTK4 local menu discovery experiment.
// This library is never installed into the session or loaded automatically.
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <dlfcn.h>

enum { MAX_WIDGETS = 4096, MAX_MENU_ITEMS = 4096, MAX_DEPTH = 32 };

typedef struct {
    GHashTable *widgets;
    GHashTable *models;
    guint widget_count;
    guint model_count;
    guint item_count;
    guint action_count;
    gboolean truncated;
} Scan;

static void scan_model(Scan *scan, GMenuModel *model, guint depth)
{
    if (depth >= MAX_DEPTH || scan->item_count >= MAX_MENU_ITEMS) {
        scan->truncated = TRUE;
        return;
    }
    if (!g_hash_table_add(scan->models, model))
        return;
    // Hold a reference so pointer identity cannot be reused during the scan.
    g_object_ref(model);
    scan->model_count++;
    gint count = g_menu_model_get_n_items(model);
    for (gint i = 0; i < count; ++i) {
        if (scan->item_count >= MAX_MENU_ITEMS) {
            scan->truncated = TRUE;
            break;
        }
        scan->item_count++;
        gchar *label = NULL;
        gchar *action = NULL;
        g_menu_model_get_item_attribute(model, i, G_MENU_ATTRIBUTE_LABEL, "s", &label);
        g_menu_model_get_item_attribute(model, i, G_MENU_ATTRIBUTE_ACTION, "s", &action);
        if (label || action) {
            g_autofree gchar *safe_label = g_strescape(label ? label : "", NULL);
            g_autofree gchar *safe_action = g_strescape(action ? action : "", NULL);
            g_print("%*slabel=\"%s\" action=\"%s\"\n",
                    (int) (depth * 2), "", safe_label, safe_action);
        }
        if (action && *action)
            scan->action_count++;
        g_free(label);
        g_free(action);
        const gchar *links[] = {G_MENU_LINK_SECTION, G_MENU_LINK_SUBMENU};
        for (guint j = 0; j < G_N_ELEMENTS(links); ++j) {
            GMenuModel *child = g_menu_model_get_item_link(model, i, links[j]);
            if (child) {
                scan_model(scan, child, depth + 1);
                g_object_unref(child);
            }
        }
    }
}

static void scan_widget(Scan *scan, GtkWidget *widget, guint depth)
{
    if (depth >= MAX_DEPTH || scan->widget_count >= MAX_WIDGETS) {
        scan->truncated = TRUE;
        return;
    }
    if (!g_hash_table_add(scan->widgets, widget))
        return;
    g_object_ref(widget);
    scan->widget_count++;

    // Standard readable GMenuModel-valued property, including compatible
    // third-party widget subclasses. No application or widget-type names.
    GParamSpec *property = g_object_class_find_property(G_OBJECT_GET_CLASS(widget), "menu-model");
    if (property && (property->flags & G_PARAM_READABLE) &&
        g_type_is_a(G_PARAM_SPEC_VALUE_TYPE(property), G_TYPE_MENU_MODEL)) {
        GMenuModel *model = NULL;
        g_object_get(widget, "menu-model", &model, NULL);
        if (model) {
            if (!g_hash_table_contains(scan->models, model)) {
                g_print("Menu model on %s (mapped=%d)\n",
                        G_OBJECT_TYPE_NAME(widget), gtk_widget_get_mapped(widget));
                scan_model(scan, model, 0);
            }
            g_object_unref(model);
        }
    }

    // Inspect existing widgets only; do not open, create or activate menus.
    for (GtkWidget *child = gtk_widget_get_first_child(widget); child; ) {
        if (scan->widget_count >= MAX_WIDGETS) {
            scan->truncated = TRUE;
            break;
        }
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        scan_widget(scan, child, depth + 1);
        child = next;
    }
}

static gboolean snapshot(gpointer unused)
{
    (void) unused;
    GListModel *windows = gtk_window_get_toplevels();
    guint count = g_list_model_get_n_items(windows);
    if (count == 0) {
        g_print("No GTK4 toplevels at snapshot time.\n");
        return G_SOURCE_REMOVE;
    }
    for (guint i = 0; i < count && i < 32; ++i) {
        GtkWindow *window = g_list_model_get_item(windows, i);
        if (!window)
            continue;
        Scan scan = {0};
        scan.widgets = g_hash_table_new_full(g_direct_hash, g_direct_equal, g_object_unref, NULL);
        scan.models = g_hash_table_new_full(g_direct_hash, g_direct_equal, g_object_unref, NULL);
        g_print("=== GTK4 window %u (mapped=%d) ===\n", i + 1,
                gtk_widget_get_mapped(GTK_WIDGET(window)));
        scan_widget(&scan, GTK_WIDGET(window), 0);
        g_print("Widgets=%u models=%u items=%u actions=%u truncated=%d\n",
                scan.widget_count, scan.model_count, scan.item_count,
                scan.action_count, scan.truncated);
        g_hash_table_unref(scan.models);
        g_hash_table_unref(scan.widgets);
        g_object_unref(window);
    }
    return G_SOURCE_REMOVE;
}

// Test entry point only: schedule the read-only snapshot on the GTK main
// context of the explicitly launched process, without replacing its menus.
int g_application_run(GApplication *application, int argc, char **argv)
{
    typedef int (*Run)(GApplication *, int, char **);
    Run real_run = (Run) dlsym(RTLD_NEXT, "g_application_run");
    if (!real_run) {
        g_printerr("GTK4 menu probe: cannot resolve g_application_run\n");
        return 1;
    }
    if (GTK_IS_APPLICATION(application)) {
        g_print("GTK4 menu probe: snapshot in 3 seconds; leave menus closed.\n");
        g_timeout_add_seconds(3, snapshot, NULL);
    }
    return real_run(application, argc, argv);
}

/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Standard GTK4 menu export fixture; no desktop-specific registration. */
#include <gtk/gtk.h>

static void invoke(GSimpleAction *action, GVariant *parameter, gpointer data)
{
    (void)action;
    (void)parameter;
    GtkLabel *label = GTK_LABEL(data);
    unsigned int count = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(label), "count")) + 1;
    g_object_set_data(G_OBJECT(label), "count", GUINT_TO_POINTER(count));
    char *message = g_strdup_printf("Command executions: %u", count);
    gtk_label_set_text(label, message);
    g_print("Window %u: %s\n", GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(label), "fixture-index")), message);
    g_free(message);
}

static void close_window(GSimpleAction *action, GVariant *parameter, gpointer data)
{
    (void)action;
    (void)parameter;
    gtk_window_close(GTK_WINDOW(data));
}

static void create_window(GtkApplication *app, unsigned int index)
{
    GtkWidget *window = gtk_application_window_new(app);
    char *title = g_strdup_printf("HUD GTK4 protocol fixture %u", index);
    gtk_window_set_title(GTK_WINDOW(window), title);
    g_free(title);
    gtk_window_set_default_size(GTK_WINDOW(window), 460, 220);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *label = gtk_label_new("Command executions: 0");
    g_object_set_data(G_OBJECT(label), "fixture-index", GUINT_TO_POINTER(index));
    gtk_box_append(GTK_BOX(box), label);
    GSimpleAction *command = g_simple_action_new("execute", NULL);
    g_signal_connect_object(command, "activate", G_CALLBACK(invoke), label, 0);
    g_action_map_add_action(G_ACTION_MAP(window), G_ACTION(command));
    g_object_unref(command);
    GSimpleAction *disabled = g_simple_action_new("disabled", NULL);
    g_signal_connect_object(disabled, "activate", G_CALLBACK(invoke), label, 0);
    g_simple_action_set_enabled(disabled, FALSE);
    g_action_map_add_action(G_ACTION_MAP(window), G_ACTION(disabled));
    g_object_unref(disabled);

    GSimpleAction *close = g_simple_action_new("close", NULL);
    g_signal_connect_object(close, "activate", G_CALLBACK(close_window), window, 0);
    g_action_map_add_action(G_ACTION_MAP(window), G_ACTION(close));
    g_object_unref(close);

    gtk_application_window_set_show_menubar(GTK_APPLICATION_WINDOW(window), TRUE);

    GSimpleAction *local_action = g_simple_action_new("local", NULL);
    g_signal_connect_object(local_action, "activate", G_CALLBACK(invoke), label, 0);
    g_action_map_add_action(G_ACTION_MAP(window), G_ACTION(local_action));
    g_object_unref(local_action);
    GMenu *local = g_menu_new();
    g_menu_append(local, "Local popover command", "win.local");
    GtkWidget *button = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(button), "Local-only menu");
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(button), G_MENU_MODEL(local));
    gtk_box_append(GTK_BOX(box), button);
    gtk_window_set_child(GTK_WINDOW(window), box);
    gtk_window_present(GTK_WINDOW(window));
    g_object_unref(local);
}

static void activate(GtkApplication *app, gpointer data)
{
    (void)data;
    GMenu *root = g_menu_new();
    GMenu *tools = g_menu_new();
    GMenu *nested = g_menu_new();
    g_menu_append(nested, "Execute fixture command", "win.execute");
    g_menu_append(nested, "Close fixture window", "win.close");
    g_menu_append(nested, "Disabled fixture command", "win.disabled");
    g_menu_append_submenu(tools, "Nested", G_MENU_MODEL(nested));
    g_menu_append_submenu(root, "Tools", G_MENU_MODEL(tools));
    gtk_application_set_menubar(app, G_MENU_MODEL(root));
    g_object_unref(nested);
    g_object_unref(tools);
    g_object_unref(root);
    create_window(app, 1);
    if (g_strcmp0(g_getenv("HUD_FIXTURE_WINDOWS"), "2") == 0)
        create_window(app, 2);
}

int main(int argc, char **argv)
{
    GtkApplication *app = gtk_application_new("io.github.neilruffell.HudGtk4Fixture",
                                               G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}

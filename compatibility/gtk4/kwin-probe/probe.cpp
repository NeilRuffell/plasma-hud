// SPDX-License-Identifier: GPL-2.0-or-later
// Experimental protocol receiver. Not a production GTK shell implementation.
#include <plugin.h>
#include <wayland_server.h>
#include <wayland/display.h>
#include <wayland/surface.h>
#include <QDebug>
#include <QPointer>
#include <QSet>
#include <wayland-server-core.h>
#include "gtk-shell-server.h"

namespace {
class Probe final : public KWin::Plugin
{
public:
    explicit Probe(wl_display *display)
    {
        m_global = wl_global_create(display, &gtk_shell1_interface, 1, this, bind);
    }

    ~Probe() override
    {
        if (m_global)
            wl_global_destroy(m_global);
        while (!m_resources.isEmpty())
            wl_resource_destroy(*m_resources.begin());
    }

    bool valid() const { return m_global != nullptr; }

private:
    struct SurfaceState {
        Probe *owner;
        QPointer<KWin::SurfaceInterface> surface;
    };

    static void bind(wl_client *client, void *data, uint32_t version, uint32_t id)
    {
        auto *self = static_cast<Probe *>(data);
        auto *resource = wl_resource_create(client, &gtk_shell1_interface, int(version), id);
        if (!resource) {
            wl_client_post_no_memory(client);
            return;
        }
        self->m_resources.insert(resource);
        wl_resource_set_implementation(resource, &shellHandlers, self, [](wl_resource *r) {
            static_cast<Probe *>(wl_resource_get_user_data(r))->m_resources.remove(r);
        });
        // Retain in-window menus. Never claim support that this probe does not implement.
        gtk_shell1_send_capabilities(resource, 0);
    }

    static void getSurface(wl_client *client, wl_resource *shell, uint32_t id, wl_resource *native)
    {
        auto *self = static_cast<Probe *>(wl_resource_get_user_data(shell));
        auto *surface = KWin::SurfaceInterface::get(native);
        if (!surface || wl_resource_get_client(native) != client) {
            wl_resource_post_error(shell, 0, "Invalid surface");
            return;
        }
        auto *resource = wl_resource_create(client, &gtk_surface1_interface, 1, id);
        if (!resource) {
            wl_client_post_no_memory(client);
            return;
        }
        auto *state = new SurfaceState{self, surface};
        self->m_resources.insert(resource);
        wl_resource_set_implementation(resource, &surfaceHandlers, state, [](wl_resource *r) {
            auto *state = static_cast<SurfaceState *>(wl_resource_get_user_data(r));
            state->owner->m_resources.remove(r);
            delete state;
        });
    }

    static void properties(wl_client *, wl_resource *resource, const char *,
                           const char *, const char *menubar, const char *windowPath,
                           const char *applicationPath, const char *bus)
    {
        auto *state = static_cast<SurfaceState *>(wl_resource_get_user_data(resource));
        if (!state->surface)
            return;
        // This prototype only confirms the metadata arrives on the correct surface.
        // The client-supplied bus name is not yet authenticated; do not invoke it.
        qInfo().noquote() << "plasma-hud GTK shell metadata:"
                          << "surface" << wl_resource_get_id(state->surface->resource())
                          << "bus" << QString::fromUtf8(bus)
                          << "menubar" << QString::fromUtf8(menubar)
                          << "window" << QString::fromUtf8(windowPath)
                          << "application" << QString::fromUtf8(applicationPath);
    }

    static void startup(wl_client *, wl_resource *, const char *) {}
    static void bell(wl_client *, wl_resource *, wl_resource *) {}
    static void modal(wl_client *, wl_resource *) {}
    static void present(wl_client *, wl_resource *, uint32_t) {}

    static constexpr struct gtk_shell1_interface shellHandlers = {getSurface, startup, bell};
    static constexpr struct gtk_surface1_interface surfaceHandlers = {properties, modal, modal, present};
    wl_global *m_global = nullptr;
    QSet<wl_resource *> m_resources;
};
}

class GtkShellProbeFactory final : public KWin::PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KWin::PluginFactory)
public:
    std::unique_ptr<KWin::Plugin> create() const override
    {
        auto *server = KWin::waylandServer();
        if (!server || !server->display())
            return {};
        auto probe = std::make_unique<Probe>(*server->display());
        if (!probe->valid())
            return {};
        return probe;
    }
};
#include "probe.moc"

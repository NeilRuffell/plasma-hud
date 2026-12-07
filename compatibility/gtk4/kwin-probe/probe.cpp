// SPDX-License-Identifier: GPL-2.0-or-later
// Experimental protocol receiver. Not a production GTK shell implementation.
#include <plugin.h>
#include <wayland_server.h>
#include <wayland/display.h>
#include <wayland/surface.h>
#include <wayland/clientconnection.h>
#include <window.h>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QVariantMap>
#include <QStringList>
#include <QRegularExpression>
#include <QHash>
#include <utility>
#include <QDebug>
#include <QPointer>
#include <QSet>
#include <wayland-server-core.h>
#include "gtk-shell-server.h"

namespace {
class Probe final : public KWin::Plugin
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.neilruffell.PlasmaHud.GtkMenus1")
public:
    explicit Probe(wl_display *display)
    {
        m_registered = QDBusConnection::sessionBus().registerObject(
            QStringLiteral("/PlasmaHud/GtkMenus"), this, QDBusConnection::ExportScriptableSlots);
        if (!m_registered)
            return;
        m_global = wl_global_create(display, &gtk_shell1_interface, 1, this, bind);
        connect(KWin::waylandServer(), &KWin::WaylandServer::windowAdded, this,
                [this](KWin::Window *) {
            for (auto *state : std::as_const(m_surfaces))
                reportAssociation(state);
        });
    }

    ~Probe() override
    {
        if (m_registered)
            QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/PlasmaHud/GtkMenus"));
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
        quint64 revision = 0;
        bool verified = false;
        QString bus;
        QString menubar;
        QString appMenu;
        QString windowPath;
        QString applicationPath;
        QUuid reportedWindow;
        QDBusServiceWatcher *serviceWatcher = nullptr;
    };

    static QUuid resolvedWindow(const SurfaceState *state)
    {
        if (!state->verified || !state->surface)
            return {};
        auto *window = KWin::waylandServer()->findWindow(state->surface.data());
        if (!window || window->surface() != state->surface.data())
            return {};
        return window->internalId();
    }

public Q_SLOTS:
    Q_SCRIPTABLE QStringList Windows() const
    {
        QStringList ids;
        for (const auto *state : m_surfaces) {
            const auto id = resolvedWindow(state);
            if (!id.isNull()) {
                const auto text = id.toString(QUuid::WithoutBraces);
                if (!ids.contains(text))
                    ids.append(text);
            }
        }
        ids.sort();
        return ids;
    }

    Q_SCRIPTABLE QVariantMap Endpoint(const QString &uuid) const
    {
        const QUuid id(uuid);
        if (id.isNull())
            return {};
        QVariantMap result;
        for (const auto *state : m_surfaces) {
            if (resolvedWindow(state) != id)
                continue;
            // Reject ambiguous claims rather than selecting an arbitrary resource.
            if (!result.isEmpty())
                return {};
            result = {{QStringLiteral("bus"), state->bus},
                      {QStringLiteral("menubar"), state->menubar},
                      {QStringLiteral("appmenu"), state->appMenu},
                      {QStringLiteral("window"), state->windowPath},
                      {QStringLiteral("application"), state->applicationPath}};
        }
        return result;
    }

private:
    static bool validPath(const QString &path)
    {
        static const QRegularExpression syntax(QStringLiteral("^/(?:[A-Za-z0-9_]+(?:/[A-Za-z0-9_]+)*)?$"));
        return path.isEmpty() || syntax.match(path).hasMatch();
    }

    static void reportAssociation(SurfaceState *state)
    {
        if (!state->verified || !state->surface)
            return;
        auto *window = KWin::waylandServer()->findWindow(state->surface.data());
        if (!window || window->surface() != state->surface.data())
            return;
        if (window->internalId().isNull() || window->internalId() == state->reportedWindow)
            return;
        state->reportedWindow = window->internalId();
        qInfo().noquote() << "plasma-hud GTK verified window:"
                          << state->reportedWindow.toString(QUuid::WithoutBraces)
                          << "bus" << state->bus << "menubar" << state->menubar
                          << "window" << state->windowPath << "application" << state->applicationPath;
    }

    void verifyEndpoint(wl_resource *resource, SurfaceState *state)
    {
        delete state->serviceWatcher;
        state->serviceWatcher = nullptr;
        state->verified = false;
        state->reportedWindow = {};
        const auto revision = ++m_revision;
        state->revision = revision;
        if (!state->surface || !state->surface->client() ||
            !state->bus.startsWith(QLatin1Char(':')) ||
            (state->menubar.isEmpty() && state->appMenu.isEmpty()) ||
            !validPath(state->menubar) || !validPath(state->appMenu) ||
            !validPath(state->windowPath) || !validPath(state->applicationPath))
            return;
        const auto clientPid = state->surface->client()->processId();
        if (clientPid <= 0)
            return;
        state->serviceWatcher = new QDBusServiceWatcher(state->bus, QDBusConnection::sessionBus(),
            QDBusServiceWatcher::WatchForUnregistration, this);
        connect(state->serviceWatcher, &QDBusServiceWatcher::serviceUnregistered, this,
                [this, resource, revision](const QString &) {
            auto *current = m_surfaces.value(resource, nullptr);
            if (!current || current->revision != revision)
                return;
            current->verified = false;
            current->reportedWindow = {};
            current->revision = ++m_revision;
        });
        auto message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("GetConnectionUnixProcessID"));
        message << state->bus;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 2000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, resource, revision, clientPid](QDBusPendingCallWatcher *finished) {
            QDBusPendingReply<uint> reply = *finished;
            finished->deleteLater();
            auto *current = m_surfaces.value(resource, nullptr);
            if (!current || current->revision != revision || !current->surface)
                return;
            if (reply.isError() || reply.value() != static_cast<uint>(clientPid)) {
                qWarning() << "plasma-hud GTK endpoint ownership not verified";
                return;
            }
            current->verified = true;
            reportAssociation(current);
        });
    }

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
        self->m_surfaces.insert(resource, state);
        wl_resource_set_implementation(resource, &surfaceHandlers, state, [](wl_resource *r) {
            auto *state = static_cast<SurfaceState *>(wl_resource_get_user_data(r));
            state->owner->m_resources.remove(r);
            state->owner->m_surfaces.remove(r);
            delete state->serviceWatcher;
            delete state;
        });
    }

    static void properties(wl_client *, wl_resource *resource, const char *,
                           const char *appMenu, const char *menubar, const char *windowPath,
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
        state->bus = QString::fromUtf8(bus);
        state->menubar = QString::fromUtf8(menubar);
        state->appMenu = QString::fromUtf8(appMenu);
        state->windowPath = QString::fromUtf8(windowPath);
        state->applicationPath = QString::fromUtf8(applicationPath);
        state->owner->verifyEndpoint(resource, state);
    }

    static void startup(wl_client *, wl_resource *, const char *) {}
    static void bell(wl_client *, wl_resource *, wl_resource *) {}
    static void modal(wl_client *, wl_resource *) {}
    static void present(wl_client *, wl_resource *, uint32_t) {}

    static constexpr struct gtk_shell1_interface shellHandlers = {getSurface, startup, bell};
    static constexpr struct gtk_surface1_interface surfaceHandlers = {properties, modal, modal, present};
    bool m_registered = false;
    wl_global *m_global = nullptr;
    QSet<wl_resource *> m_resources;
    QHash<wl_resource *, SurfaceState *> m_surfaces;
    quint64 m_revision = 0;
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

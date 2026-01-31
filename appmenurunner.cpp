#include "appmenurunner.h"

#include <KLocalizedString>
#include <KWindowInfo>
#include <KX11Extras>
#include <KWindowSystem>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QGuiApplication>
#include <QMutexLocker>
#include <QLoggingCategory>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

Q_LOGGING_CATEGORY(APPMENU_RUNNER, "krunner.appmenu")

#include <xcb/xcb.h>
#include <xcb/xcb_atom.h>

K_PLUGIN_CLASS_WITH_JSON(AppMenuRunner, "metadata.json")

static const QString kwinScriptContent = QStringLiteral(
    "workspace.windowActivated.connect(function(window) {\n"
    "    if (!window) return;\n"
    "    callDBus('org.kde.krunner.appmenu', '/AppMenuRunner',\n"
    "             'org.kde.krunner.AppMenuRunner', 'activeWindowChanged',\n"
    "             window.pid);\n"
    "});\n"
    "// Send the topmost normal window so the menu cache is populated on first launch.\n"
    "// Don't exclude activeWindow — on first launch KRunner may not have focus yet,\n"
    "// so activeWindow could be the real app we want.\n"
    "var stack = workspace.stackingOrder;\n"
    "for (var i = stack.length - 1; i >= 0; i--) {\n"
    "    var w = stack[i];\n"
    "    if (w.normalWindow && w.pid > 0) {\n"
    "        callDBus('org.kde.krunner.appmenu', '/AppMenuRunner',\n"
    "                 'org.kde.krunner.AppMenuRunner', 'activeWindowChanged',\n"
    "                 w.pid);\n"
    "        break;\n"
    "    }\n"
    "}\n"
);

AppMenuRunner::AppMenuRunner(QObject *parent, const KPluginMetaData &metadata)
    : KRunner::AbstractRunner(parent, metadata)
{
    // Note: org.kde.kappmenuview is registered by the kappmenuview-register
    // systemd service at login, so apps export their menus before KRunner loads.

    if (KWindowSystem::isPlatformX11()) {
        initX11();
    } else if (KWindowSystem::isPlatformWayland()) {
        initWayland();
    }
}

AppMenuRunner::~AppMenuRunner()
{
    if (m_kwinScriptId >= 0) {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Scripting/Script%1").arg(m_kwinScriptId),
            QStringLiteral("org.kde.kwin.Script"),
            QStringLiteral("stop")
        );
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);

        msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Scripting"),
            QStringLiteral("org.kde.kwin.Scripting"),
            QStringLiteral("unloadScript")
        );
        msg << QStringLiteral("krunner-appmenu-watcher");
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
    }
}

void AppMenuRunner::initX11()
{
    m_lastRealWindow = KX11Extras::activeWindow();
    connect(KX11Extras::self(), &KX11Extras::activeWindowChanged,
            this, &AppMenuRunner::onActiveWindowChangedX11);
}

void AppMenuRunner::initWayland()
{
    // Register our DBus object so the KWin script can call us
    QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.krunner.appmenu"));
    QDBusConnection::sessionBus().registerObject(
        QStringLiteral("/AppMenuRunner"), this,
        QDBusConnection::ExportAllSlots);

    // Write the KWin script to a temp file and load it
    QString scriptDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                        + QStringLiteral("/krunner-appmenu");
    QDir().mkpath(scriptDir);
    QString scriptPath = scriptDir + QStringLiteral("/watcher.js");

    QFile f(scriptPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(kwinScriptContent.toUtf8());
        f.close();
    } else {
        qCWarning(APPMENU_RUNNER) << "Failed to write KWin script to" << scriptPath;
        return;
    }

    // Unload any previous instance
    QDBusMessage unload = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Scripting"),
        QStringLiteral("org.kde.kwin.Scripting"),
        QStringLiteral("unloadScript")
    );
    unload << QStringLiteral("krunner-appmenu-watcher");
    QDBusConnection::sessionBus().call(unload, QDBus::Block, 500);

    // Load the script
    QDBusMessage load = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Scripting"),
        QStringLiteral("org.kde.kwin.Scripting"),
        QStringLiteral("loadScript")
    );
    load << scriptPath << QStringLiteral("krunner-appmenu-watcher");
    QDBusReply<int> reply = QDBusConnection::sessionBus().call(load, QDBus::Block, 1000);
    if (!reply.isValid()) {
        qCWarning(APPMENU_RUNNER) << "Failed to load KWin script:" << reply.error().message();
        return;
    }
    m_kwinScriptId = reply.value();
    qCDebug(APPMENU_RUNNER) << "Loaded KWin script with id" << m_kwinScriptId;

    // Run the script
    QDBusMessage run = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Scripting/Script%1").arg(m_kwinScriptId),
        QStringLiteral("org.kde.kwin.Script"),
        QStringLiteral("run")
    );
    QDBusConnection::sessionBus().call(run, QDBus::Block, 1000);
}

void AppMenuRunner::activeWindowChanged(int pid)
{
    qCDebug(APPMENU_RUNNER) << "Active window PID:" << pid;
    if (pid <= 0) {
        return;
    }

    MenuService service = findMenuForPid(static_cast<uint>(pid));
    qCDebug(APPMENU_RUNNER) << "Found menu service:" << service.serviceName << service.objectPath;

    // Only update cache if we found a menu; ignore windows without menus (e.g. KRunner itself)
    if (!service.serviceName.isEmpty()) {
        QMutexLocker locker(&m_mutex);
        m_cachedService = service;
    }
}

AppMenuRunner::MenuService AppMenuRunner::findMenuForPid(uint pid)
{
    auto *iface = QDBusConnection::sessionBus().interface();
    if (!iface) {
        return {};
    }

    QDBusReply<QStringList> namesReply = iface->registeredServiceNames();
    if (!namesReply.isValid()) {
        return {};
    }

    for (const QString &service : namesReply.value()) {
        QDBusReply<uint> pidReply = iface->servicePid(service);
        if (!pidReply.isValid() || pidReply.value() != pid) {
            continue;
        }

        // Found a service owned by this PID. Check if it has /MenuBar/* with dbusmenu.
        // Introspect /MenuBar to find children
        QDBusMessage introspect = QDBusMessage::createMethodCall(
            service, QStringLiteral("/MenuBar"),
            QStringLiteral("org.freedesktop.DBus.Introspectable"),
            QStringLiteral("Introspect")
        );
        QDBusReply<QString> xml = QDBusConnection::sessionBus().call(introspect, QDBus::Block, 300);
        if (!xml.isValid()) {
            continue;
        }

        // Parse child nodes from introspection XML - look for <node name="N"/>
        QString xmlStr = xml.value();
        int pos = 0;
        while (true) {
            int idx = xmlStr.indexOf(QStringLiteral("<node name=\""), pos);
            if (idx < 0) break;
            idx += 12; // skip '<node name="'
            int end = xmlStr.indexOf(QLatin1Char('"'), idx);
            if (end < 0) break;
            QString childName = xmlStr.mid(idx, end - idx);
            pos = end + 1;

            QString childPath = QStringLiteral("/MenuBar/") + childName;

            // Check if this child has com.canonical.dbusmenu interface
            QDBusMessage childIntrospect = QDBusMessage::createMethodCall(
                service, childPath,
                QStringLiteral("org.freedesktop.DBus.Introspectable"),
                QStringLiteral("Introspect")
            );
            QDBusReply<QString> childXml = QDBusConnection::sessionBus().call(childIntrospect, QDBus::Block, 300);
            if (childXml.isValid() && childXml.value().contains(QStringLiteral("com.canonical.dbusmenu"))) {
                return {service, childPath};
            }
        }
    }

    return {};
}

void AppMenuRunner::onActiveWindowChangedX11(WId id)
{
    if (id == 0) {
        return;
    }
    KWindowInfo info(id, NET::WMWindowType);
    auto type = info.windowType(NET::AllTypesMask);
    if (type == NET::Unknown || type == NET::Normal || type == NET::Dialog) {
        QMutexLocker locker(&m_mutex);
        m_lastRealWindow = id;
    }
}

// --- X11 helpers ---

static QByteArray xcbGetStringProperty(xcb_connection_t *conn, xcb_window_t window, xcb_atom_t atom)
{
    auto cookie = xcb_get_property(conn, false, window, atom, XCB_ATOM_STRING, 0, 1024);
    auto *reply = xcb_get_property_reply(conn, cookie, nullptr);
    if (!reply) {
        return {};
    }
    QByteArray result;
    if (reply->type == XCB_ATOM_STRING && reply->format == 8) {
        result = QByteArray(static_cast<const char *>(xcb_get_property_value(reply)),
                            xcb_get_property_value_length(reply));
    }
    free(reply);
    return result;
}

static xcb_atom_t xcbInternAtom(xcb_connection_t *conn, const char *name)
{
    auto cookie = xcb_intern_atom(conn, false, strlen(name), name);
    auto *reply = xcb_intern_atom_reply(conn, cookie, nullptr);
    if (!reply) {
        return XCB_ATOM_NONE;
    }
    xcb_atom_t atom = reply->atom;
    free(reply);
    return atom;
}

AppMenuRunner::MenuService AppMenuRunner::getMenuForWindowX11(WId windowId)
{
    if (windowId == 0) {
        return {};
    }

    auto *conn = xcb_connect(nullptr, nullptr);
    if (!conn || xcb_connection_has_error(conn)) {
        if (conn) xcb_disconnect(conn);
        return {};
    }

    xcb_atom_t atomService = xcbInternAtom(conn, "_KDE_NET_WM_APPMENU_SERVICE_NAME");
    xcb_atom_t atomPath = xcbInternAtom(conn, "_KDE_NET_WM_APPMENU_OBJECT_PATH");

    QByteArray serviceName = xcbGetStringProperty(conn, windowId, atomService);
    QByteArray objectPath = xcbGetStringProperty(conn, windowId, atomPath);

    xcb_disconnect(conn);

    if (serviceName.isEmpty() || objectPath.isEmpty()) {
        return {};
    }

    return {QString::fromUtf8(serviceName), QString::fromUtf8(objectPath)};
}

// --- Menu fetching (shared) ---

void AppMenuRunner::flattenMenu(const QDBusArgument &arg, const QString &parentPath, QList<MenuItem> &items)
{
    arg.beginStructure();

    int id;
    arg >> id;

    QVariantMap props;
    arg.beginMap();
    while (!arg.atEnd()) {
        arg.beginMapEntry();
        QString key;
        QDBusVariant val;
        arg >> key >> val;
        props[key] = val.variant();
        arg.endMapEntry();
    }
    arg.endMap();

    QString label = props.value(QStringLiteral("label")).toString();
    label.remove(QLatin1Char('_'));
    bool enabled = !props.contains(QStringLiteral("enabled")) || props.value(QStringLiteral("enabled")).toBool();
    QString type = props.value(QStringLiteral("type")).toString();
    bool visible = !props.contains(QStringLiteral("visible")) || props.value(QStringLiteral("visible")).toBool();
    QString iconName = props.value(QStringLiteral("icon-name")).toString();

    QString currentPath;
    if (!label.isEmpty() && id != 0) {
        currentPath = parentPath.isEmpty() ? label : parentPath + QStringLiteral(" > ") + label;
    } else {
        currentPath = parentPath;
    }

    arg.beginArray();
    bool hasChildren = false;
    while (!arg.atEnd()) {
        hasChildren = true;
        QVariant childVariant;
        arg >> childVariant;
        QDBusArgument childArg = childVariant.value<QDBusArgument>();
        flattenMenu(childArg, currentPath, items);
    }
    arg.endArray();

    arg.endStructure();

    if (!hasChildren && !label.isEmpty() && id != 0
        && type != QStringLiteral("separator") && visible && enabled) {
        items.append({id, label, currentPath, iconName});
    }
}

QList<MenuItem> AppMenuRunner::getMenuItems(const QString &service, const QString &path)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        service,
        path,
        QStringLiteral("com.canonical.dbusmenu"),
        QStringLiteral("GetLayout")
    );
    msg << 0
        << -1
        << QStringList{QStringLiteral("label"), QStringLiteral("type"),
                       QStringLiteral("enabled"), QStringLiteral("visible"),
                       QStringLiteral("icon-name")};

    QDBusMessage reply = QDBusConnection::sessionBus().call(msg, QDBus::Block, 500);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        return {};
    }

    QDBusArgument layoutArg = reply.arguments().at(1).value<QDBusArgument>();
    QList<MenuItem> items;
    flattenMenu(layoutArg, QString(), items);
    return items;
}

// --- KRunner interface ---

void AppMenuRunner::match(KRunner::RunnerContext &context)
{
    const QString query = context.query();
    if (query.length() < 3) {
        return;
    }

    MenuService menuService;

    if (KWindowSystem::isPlatformX11()) {
        WId windowId;
        {
            QMutexLocker locker(&m_mutex);
            windowId = m_lastRealWindow;
        }
        menuService = getMenuForWindowX11(windowId);
    } else {
        QMutexLocker locker(&m_mutex);
        menuService = m_cachedService;
    }

    qCDebug(APPMENU_RUNNER) << "match() service:" << menuService.serviceName << "path:" << menuService.objectPath;

    if (menuService.serviceName.isEmpty() || menuService.objectPath.isEmpty()) {
        qCDebug(APPMENU_RUNNER) << "No menu service available";
        return;
    }

    auto items = getMenuItems(menuService.serviceName, menuService.objectPath);
    qCDebug(APPMENU_RUNNER) << "Got" << items.size() << "menu items";
    if (items.isEmpty()) {
        return;
    }

    const QString queryLower = query.toLower();
    QList<KRunner::QueryMatch> matches;

    for (const auto &item : items) {
        if (!context.isValid()) {
            return;
        }

        const QString labelLower = item.label.toLower();
        const QString pathLower = item.path.toLower();

        bool isMatch = false;
        float relevance = 0.0;

        if (labelLower == queryLower) {
            isMatch = true;
            relevance = 1.0;
        } else if (labelLower.startsWith(queryLower)) {
            isMatch = true;
            relevance = 1.0;
        } else if (labelLower.contains(queryLower)) {
            isMatch = true;
            relevance = 0.9;
        } else if (pathLower.contains(queryLower)) {
            isMatch = true;
            relevance = 0.8;
        } else {
            int qi = 0;
            for (int li = 0; li < labelLower.length() && qi < queryLower.length(); ++li) {
                if (labelLower[li] == queryLower[qi]) {
                    ++qi;
                }
            }
            if (qi == queryLower.length()) {
                isMatch = true;
                relevance = 0.7;
            }
        }

        if (isMatch) {
            KRunner::QueryMatch match(this);
            match.setText(item.path);
            match.setIconName(item.iconName.isEmpty() ? QStringLiteral("application-menu") : item.iconName);
            match.setRelevance(relevance);
            match.setCategoryRelevance(KRunner::QueryMatch::CategoryRelevance::Highest);

            QVariantList data;
            data << menuService.serviceName << menuService.objectPath << item.id;
            match.setData(data);
            matches.append(match);
        }
    }

    context.addMatches(matches);
}

void AppMenuRunner::run(const KRunner::RunnerContext &context, const KRunner::QueryMatch &match)
{
    Q_UNUSED(context)

    QVariantList data = match.data().toList();
    if (data.size() < 3) {
        return;
    }

    const QString service = data.at(0).toString();
    const QString path = data.at(1).toString();
    const int itemId = data.at(2).toInt();

    QDBusMessage aboutToShow = QDBusMessage::createMethodCall(
        service, path,
        QStringLiteral("com.canonical.dbusmenu"),
        QStringLiteral("AboutToShow")
    );
    aboutToShow << 0;
    QDBusConnection::sessionBus().call(aboutToShow, QDBus::Block, 200);

    QDBusMessage msg = QDBusMessage::createMethodCall(
        service,
        path,
        QStringLiteral("com.canonical.dbusmenu"),
        QStringLiteral("Event")
    );
    msg << itemId
        << QStringLiteral("clicked")
        << QVariant::fromValue(QDBusVariant(0))
        << static_cast<uint>(QDateTime::currentSecsSinceEpoch());

    QDBusConnection::sessionBus().call(msg, QDBus::Block, 500);
}

#include "appmenurunner.moc"

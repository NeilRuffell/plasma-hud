// SPDX-License-Identifier: GPL-2.0-or-later
// Isolated multi-window converter test. Not yet a production service.
#include "window.h"
#include "gtkmenuendpoint.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusArgument>
#include <QDBusVariant>
#include <QDebug>
#include <QHash>
#include <QProcess>
#include <QTimer>
#include <QUuid>
#include <QTextStream>
#include <optional>

static const QString iface = QStringLiteral("com.canonical.dbusmenu");
static const QString control = QStringLiteral("io.github.neilruffell.HudConverterTest.Control");
static const QString controlPath = QStringLiteral("/Converter");

static QDBusMessage registryCall(const QString &method, const QString &uuid = {})
{
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"),
        QStringLiteral("/PlasmaHud/GtkMenus"), QStringLiteral("io.github.neilruffell.PlasmaHud.GtkMenus1"), method);
    if (!uuid.isEmpty())
        msg << uuid;
    return QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
}

using GtkMenuEndpoint::workerService;

class WorkerControl final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.neilruffell.HudConverterTest.Control")
public:
    QString menuPath;
public Q_SLOTS:
    Q_SCRIPTABLE QString MenuPath() const { return menuPath; }
};

// Separate process and D-Bus connection per window deliberately preserve
// independent GMenu subscriptions even when windows share a menu model.
class Supervisor final : public QObject
{
public:
    explicit Supervisor(QObject *parent) : QObject(parent)
    {
        connect(&timer, &QTimer::timeout, this, [this] { reconcile(); });
        timer.start(400);
    }
    ~Supervisor() override
    {
        timer.stop();
        for (auto *process : workers) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
private:
    void reconcile()
    {
        QDBusReply<QStringList> reply(registryCall(QStringLiteral("Windows")));
        const auto ids = reply.isValid() ? reply.value() : QStringList{};
        // Fail closed if KWin or its registry disappears.
        for (const auto &uuid : workers.keys()) {
            auto *process = workers.value(uuid);
            if (!ids.contains(uuid)) {
                workers.remove(uuid);
                process->kill();
                process->waitForFinished(1000);
                process->deleteLater();
            } else if (process->state() == QProcess::NotRunning) {
                workers.remove(uuid);
                process->deleteLater();
            }
        }
        for (const auto &uuid : ids) {
            if (workers.contains(uuid) || workerService(uuid).isEmpty())
                continue;
            auto *process = new QProcess(this);
            process->setProcessChannelMode(QProcess::ForwardedChannels);
            workers.insert(uuid, process);
            process->start(QCoreApplication::applicationFilePath(),
                           {QStringLiteral("--serve"), uuid});
        }
    }
    QTimer timer;
    QHash<QString, QProcess *> workers;
};

static QString menuPath(const QString &uuid)
{
    const auto destination = workerService(uuid);
    if (destination.isEmpty())
        return {};
    auto msg = QDBusMessage::createMethodCall(destination, controlPath, control, QStringLiteral("MenuPath"));
    QDBusReply<QString> reply(QDBusConnection::sessionBus().call(msg, QDBus::Block, 1000));
    return reply.isValid() ? reply.value() : QString{};
}

static std::optional<int> findChild(const QString &destination, const QString &path, int parent, const QString &label, bool enabledOnly = true)
{
    auto msg = QDBusMessage::createMethodCall(destination, path, iface, QStringLiteral("GetLayout"));
    msg << parent << 1 << QStringList{};
    auto result = QDBusConnection::sessionBus().call(msg, QDBus::Block, 3000);
    if (result.type() != QDBusMessage::ReplyMessage || result.arguments().size() != 2) {
        qWarning() << "GetLayout failed" << parent << result.errorMessage();
        return {};
    }
    auto layout = qdbus_cast<DBusMenuLayoutItem>(result.arguments().at(1));
    for (const auto &item : layout.children) {
        qInfo().noquote() << "Converted item" << item.id << item.properties.value(QStringLiteral("label")).toString();
        if (item.properties.value(QStringLiteral("label")).toString() == label &&
            (!enabledOnly || item.properties.value(QStringLiteral("enabled"), true).toBool()))
            return item.id;
    }
    return {};
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    DBusMenuTypes_register();
    if (args.size() == 2 && args.at(1) == QStringLiteral("--list")) {
        QDBusReply<QStringList> reply(registryCall(QStringLiteral("Windows")));
        if (!reply.isValid()) {
            qWarning() << reply.error().message();
            return 6;
        }
        QTextStream out(stdout);
        for (const auto &uuid : reply.value())
            out << uuid << Qt::endl;
        return 0;
    }
    if (args.size() == 2 && args.at(1) == QStringLiteral("--manage")) {
        if (!QDBusConnection::sessionBus().registerService(QStringLiteral("io.github.neilruffell.HudConverterTest.Supervisor")))
            return 1;
        Supervisor supervisor(&app);
        return app.exec();
    }
    if (args.size() == 3 && args.at(1) == QStringLiteral("--serve")) {
        const auto uuid = args.at(2);
        const auto destination = workerService(uuid);
        QDBusReply<QVariantMap> reply(registryCall(QStringLiteral("Endpoint"), uuid));
        if (destination.isEmpty() || !reply.isValid() || reply.value().isEmpty())
            return 7;
        const auto endpoint = reply.value();
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerService(destination))
            return 1;
        Window window(endpoint.value(QStringLiteral("bus")).toString());
        window.setMenuBarObjectPath(endpoint.value(QStringLiteral("menubar")).toString());
        window.setApplicationMenuObjectPath(endpoint.value(QStringLiteral("appmenu")).toString());
        window.setWindowObjectPath(endpoint.value(QStringLiteral("window")).toString());
        window.setApplicationObjectPath(endpoint.value(QStringLiteral("application")).toString());
        WorkerControl status;
        if (!bus.registerObject(controlPath, &status, QDBusConnection::ExportScriptableSlots))
            return 1;
        QObject::connect(&window, &Window::requestWriteWindowProperties, &status, [&] {
            status.menuPath = window.proxyObjectPath();
        });
        QObject::connect(&window, &Window::requestRemoveWindowProperties, &status, [&] {
            status.menuPath.clear();
        });
        // Check for changed metadata as well as loss of the window. A worker
        // exits rather than serving an endpoint that no longer matches.
        QTimer guard;
        QObject::connect(&guard, &QTimer::timeout, &app, [&] {
            QDBusReply<QVariantMap> current(registryCall(QStringLiteral("Endpoint"), uuid));
            if (!current.isValid() || current.value() != endpoint)
                app.quit();
        });
        guard.start(400);
        window.init();
        return app.exec();
    }
    if (args.size() == 3 && args.at(1) == QStringLiteral("--path")) {
        const auto path = menuPath(args.at(2));
        if (path.isEmpty())
            return 8;
        QTextStream(stdout) << path << Qt::endl;
        return 0;
    }
    if (args.size() == 3 && args.at(1) == QStringLiteral("--negative")) {
        const auto destination = workerService(args.at(2));
        const auto path = menuPath(args.at(2));
        if (path.isEmpty()) return 8;
        const auto tools = findChild(destination, path, 0, QStringLiteral("Tools"));
        if (!tools) return 2;
        const auto nested = findChild(destination, path, *tools, QStringLiteral("Nested"));
        if (!nested) return 3;
        const auto disabled = findChild(destination, path, *nested, QStringLiteral("Disabled fixture command"), false);
        if (!disabled) return 4;
        for (int id : {0, -1, 2000000, 2000999, *disabled}) {
            auto event = QDBusMessage::createMethodCall(destination, path, iface, QStringLiteral("Event"));
            event << id << QStringLiteral("clicked") << QVariant::fromValue(QDBusVariant(QVariant(0))) << uint(0);
            if (!QDBusConnection::sessionBus().send(event)) return 5;
        }
        // Round trip on the same connection ensures the worker is still alive.
        if (menuPath(args.at(2)).isEmpty()) return 8;
        return 0;
    }
    if (args.size() == 3 && (args.at(1) == QStringLiteral("--verify") ||
                             args.at(1) == QStringLiteral("--close"))) {
        const auto destination = workerService(args.at(2));
        const auto path = menuPath(args.at(2));
        if (path.isEmpty())
            return 8;
        const auto tools = findChild(destination, path, 0, QStringLiteral("Tools"));
        if (!tools) return 2;
        const auto nested = findChild(destination, path, *tools, QStringLiteral("Nested"));
        if (!nested) return 3;
        const auto label = args.at(1) == QStringLiteral("--close")
            ? QStringLiteral("Close fixture window") : QStringLiteral("Execute fixture command");
        const auto command = findChild(destination, path, *nested, label);
        if (!command) return 4;
        auto event = QDBusMessage::createMethodCall(destination, path, iface, QStringLiteral("Event"));
        event << *command << QStringLiteral("clicked")
              << QVariant::fromValue(QDBusVariant(QVariant(0))) << uint(0);
        if (!QDBusConnection::sessionBus().send(event))
            return 5;
        qInfo() << "Converted command event sent";
        return 0;
    }
    return 64;
}
#include "converter-test.moc"

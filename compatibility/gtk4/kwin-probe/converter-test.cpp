// SPDX-License-Identifier: GPL-2.0-or-later
// Isolated test driver, not a production service.
#include "window.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QTextStream>
#include <QDBusArgument>
#include <QDBusVariant>
#include <QDebug>
#include <QTimer>
#include <optional>

static const QString service = QStringLiteral("io.github.neilruffell.HudConverterTest");
static const QString iface = QStringLiteral("com.canonical.dbusmenu");

static QDBusMessage registryCall(const QString &method, const QString &uuid = {})
{
    auto msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"),
        QStringLiteral("/PlasmaHud/GtkMenus"), QStringLiteral("io.github.neilruffell.PlasmaHud.GtkMenus1"), method);
    if (!uuid.isEmpty())
        msg << uuid;
    return QDBusConnection::sessionBus().call(msg, QDBus::Block, 2000);
}

static std::optional<int> findChild(const QString &path, int parent, const QString &label)
{
    auto msg = QDBusMessage::createMethodCall(service, path, iface, QStringLiteral("GetLayout"));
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
            item.properties.value(QStringLiteral("enabled"), true).toBool())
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
    if (args.size() == 3 && args.at(1) == QStringLiteral("--serve")) {
        QDBusReply<QVariantMap> reply(registryCall(QStringLiteral("Endpoint"), args.at(2)));
        if (!reply.isValid() || reply.value().isEmpty()) {
            qWarning() << "No verified endpoint for window" << args.at(2);
            return 7;
        }
        const auto endpoint = reply.value();
        if (!QDBusConnection::sessionBus().registerService(service))
            return 1;
        Window window(endpoint.value(QStringLiteral("bus")).toString());
        window.setMenuBarObjectPath(endpoint.value(QStringLiteral("menubar")).toString());
        window.setApplicationMenuObjectPath(endpoint.value(QStringLiteral("appmenu")).toString());
        window.setWindowObjectPath(endpoint.value(QStringLiteral("window")).toString());
        window.setApplicationObjectPath(endpoint.value(QStringLiteral("application")).toString());
        QObject::connect(&window, &Window::requestWriteWindowProperties, &app, [&] {
            qInfo().noquote() << "CONVERTER_READY" << window.proxyObjectPath();
        });
        window.init();
        QTimer::singleShot(20000, &app, &QCoreApplication::quit);
        return app.exec();
    }
    if (args.size() == 3 && args.at(1) == QStringLiteral("--verify")) {
        const auto path = args.at(2);
        const auto tools = findChild(path, 0, QStringLiteral("Tools"));
        if (!tools) return 2;
        const auto nested = findChild(path, *tools, QStringLiteral("Nested"));
        if (!nested) return 3;
        const auto command = findChild(path, *nested, QStringLiteral("Execute fixture command"));
        if (!command) return 4;
        auto event = QDBusMessage::createMethodCall(service, path, iface, QStringLiteral("Event"));
        event << *command << QStringLiteral("clicked")
              << QVariant::fromValue(QDBusVariant(QVariant(0))) << uint(0);
        if (!QDBusConnection::sessionBus().send(event))
            return 5;
        qInfo() << "Converted command event sent";
        return 0;
    }
    return 64;
}

// SPDX-License-Identifier: GPL-2.0-or-later
// Isolated test driver, not a production service.
#include "window.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusArgument>
#include <QDBusVariant>
#include <QDebug>
#include <QTimer>
#include <optional>

static const QString service = QStringLiteral("io.github.neilruffell.HudConverterTest");
static const QString iface = QStringLiteral("com.canonical.dbusmenu");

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
    if (args.size() == 6 && args.at(1) == QStringLiteral("--serve")) {
        if (!QDBusConnection::sessionBus().registerService(service))
            return 1;
        Window window(args.at(2));
        window.setMenuBarObjectPath(args.at(3));
        window.setWindowObjectPath(args.at(4));
        window.setApplicationObjectPath(args.at(5));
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

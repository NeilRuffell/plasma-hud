// SPDX-License-Identifier: GPL-2.0-or-later
#include "dbusmenuimporter.h"
#include "dbusmenutypes_p.h"

#include <QAction>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QMenu>
#include <QSet>
#include <QThread>
#include <QDebug>
#include <functional>

namespace
{
const QString service = QStringLiteral("org.example.HudMenuTest");
const QString path = QStringLiteral("/Menu");
const QString iface = QStringLiteral("com.canonical.dbusmenu");

class Exporter : public QDBusVirtualObject
{
public:
    QSet<int> prepared;
    QSet<int> opened;
    QSet<int> closed;
    QList<int> clicked;
    bool extra = false;
    bool removed = false;

    QString introspect(const QString &) const override
    {
        return QStringLiteral("<interface name=\"com.canonical.dbusmenu\"/>");
    }

    DBusMenuLayoutItem layout(int id) const
    {
        const auto submenu = [](int itemId, const QString &label) {
            return DBusMenuLayoutItem{itemId, {{QStringLiteral("label"), label},
                {QStringLiteral("children-display"), QStringLiteral("submenu")}}, {}};
        };
        const auto leaf = [](int itemId, const QString &label) {
            return DBusMenuLayoutItem{itemId, {{QStringLiteral("label"), label}}, {}};
        };
        DBusMenuLayoutItem item{id, {}, {}};
        if (id == 0) {
            if (!removed) {
                item.children << submenu(1, QStringLiteral("_File"));
            }
        } else if (id == 1 && prepared.contains(1)) {
            item.children << submenu(2, QStringLiteral("_Export"));
        } else if (id == 2 && opened.contains(2)) {
            item.children << submenu(3, QStringLiteral("_Formats"));
        } else if (id == 3 && prepared.contains(3) && opened.contains(3)) {
            item.children << leaf(4, QStringLiteral("_Deep Action"));
            if (extra) {
                item.children << submenu(5, QStringLiteral("_New Branch"));
            }
        } else if (id == 5 && prepared.contains(5)) {
            item.children << leaf(6, QStringLiteral("_Dynamic Action"));
        }
        return item;
    }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (message.interface() != iface) {
            return false;
        }
        const auto args = message.arguments();
        const int id = args.value(0).toInt();
        if (message.member() == QStringLiteral("AboutToShow")) {
            prepared.insert(id);
            connection.send(message.createReply(QVariant::fromValue(false)));
            return true;
        }
        if (message.member() == QStringLiteral("GetLayout")) {
            connection.send(message.createReply(QList<QVariant>{QVariant::fromValue(1u), QVariant::fromValue(layout(id))}));
            return true;
        }
        if (message.member() == QStringLiteral("Event")) {
            const auto event = args.value(1).toString();
            if (event == QStringLiteral("opened")) {
                opened.insert(id);
            } else if (event == QStringLiteral("closed")) {
                closed.insert(id);
            } else if (event == QStringLiteral("clicked")) {
                clicked.append(id);
            }
            if (message.isReplyRequired()) {
                connection.send(message.createReply());
            }
            return true;
        }
        return false;
    }
};

bool waitFor(const std::function<bool()> &condition, int timeout = 5000)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!condition() && elapsed.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return condition();
}

bool require(bool result, const char *message)
{
    if (!result) {
        qCritical() << message;
    }
    return result;
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    DBusMenuTypes_register();
    auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("hud-test-exporter"));
    Exporter exporter;
    if (!require(bus.registerService(service) && bus.registerVirtualObject(path, &exporter), "Failed to register mock exporter")) {
        return 1;
    }

    DBusMenuImporter importer(service, path);
    QObject::connect(&importer, &DBusMenuImporter::menuUpdated, &importer, [&importer](QMenu *) {
        importer.prefetchMenuTree();
    });
    if (!require(waitFor([&] { return importer.actionForId(4) && exporter.closed.contains(3) && !importer.isPrefetching(); }),
                 "Nested lazy action was not discovered without opening any local menu")) {
        return 1;
    }
    auto *deep = importer.actionForId(4);
    if (!require(deep->text() == QStringLiteral("&Deep Action"), "Incorrect nested action label")) {
        return 1;
    }
    auto *branch = importer.actionForId(3);
    if (!require(branch && branch->menu() && branch->menu()->actions().contains(deep), "Nested menu hierarchy was not preserved")) {
        return 1;
    }
    deep->trigger();
    if (!require(waitFor([&] { return exporter.clicked.contains(4); }), "Activation did not reach exporter")) {
        return 1;
    }

    exporter.extra = true;
    auto changed = QDBusMessage::createSignal(path, iface, QStringLiteral("LayoutUpdated"));
    changed << 2u << 3;
    bus.send(changed);
    if (!require(waitFor([&] { return importer.actionForId(6) && !importer.isPrefetching(); }),
                 "Dynamically added lazy submenu was not indexed")) {
        return 1;
    }

    DBusMenuItemList updates{{4, {{QStringLiteral("enabled"), false}}}};
    auto properties = QDBusMessage::createSignal(path, iface, QStringLiteral("ItemsPropertiesUpdated"));
    properties << QVariant::fromValue(updates) << QVariant::fromValue(DBusMenuItemKeysList{});
    bus.send(properties);
    if (!require(waitFor([&] { return !deep->isEnabled(); }), "Property update did not reach imported action")) {
        return 1;
    }

    exporter.removed = true;
    auto removed = QDBusMessage::createSignal(path, iface, QStringLiteral("LayoutUpdated"));
    removed << 3u << 0;
    bus.send(removed);
    if (!require(waitFor([&] { return !importer.actionForId(1) && !importer.actionForId(4) && !importer.actionForId(6); }),
                 "Removed submenu left stale descendant IDs")) {
        return 1;
    }
    qInfo() << "Lazy menu discovery, dynamic insertion, property updates, activation and removal passed";
    return 0;
}

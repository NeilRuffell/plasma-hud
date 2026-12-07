// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the real HUD importer and temporary search interface against a
// converter in the isolated Wayland test session. No fixture-specific code
// enters either production component.
#include "dbusmenuimporter.h"
#include "hudsearchwidget.h"
#include "gtkmenuendpoint.h"
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QThread>
#include <QDebug>
#include <functional>

static bool waitFor(const std::function<bool()> &condition, int timeout = 8000)
{
    QElapsedTimer clock;
    clock.start();
    while (!condition() && clock.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return condition();
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 2)
        return 64;
    const auto service = GtkMenuEndpoint::workerService(args.at(1));
    if (service.isEmpty())
        return 1;
    auto request = QDBusMessage::createMethodCall(service,
        QStringLiteral("/Converter"),
        QStringLiteral("io.github.neilruffell.HudConverterTest.Control"),
        QStringLiteral("MenuPath"));
    QDBusReply<QString> reply(QDBusConnection::sessionBus().call(request, QDBus::Block, 2000));
    if (!reply.isValid() || reply.value().isEmpty()) {
        qCritical() << "No ready converted menu for UUID" << args.at(1);
        return 2;
    }

    DBusMenuImporter importer(service, reply.value());
    HudSearchWidget widget;
    widget.setAvailableSize(QSize(800, 600));
    widget.show();
    const auto refresh = [&] {
        widget.setIndexingState(importer.isPrefetching(), importer.hasPrefetchErrors());
        widget.setMenuRoot(importer.menu());
    };
    QObject::connect(&importer, &DBusMenuImporter::menuUpdated, &widget, [&](QMenu *) {
        importer.prefetchMenuTree();
        refresh();
    });
    QObject::connect(&importer, &DBusMenuImporter::searchContentsChanged, &widget, refresh);
    QObject::connect(&importer, &DBusMenuImporter::prefetchStateChanged, &widget, refresh);
    auto *input = widget.findChild<QLineEdit *>(QStringLiteral("hudSearchInput"));
    auto *results = widget.findChild<QListWidget *>(QStringLiteral("hudSearchResults"));
    if (!input || !results)
        return 3;
    input->setText(QStringLiteral("execute fixture command"));
    importer.updateMenu();
    if (!waitFor([&] {
        return results->count() == 1 && !importer.isPrefetching();
    })) {
        qCritical() << "HUD did not discover the nested GTK4 action" << results->count()
                    << "indexing" << importer.isPrefetching() << "errors" << importer.hasPrefetchErrors();
        return 4;
    }
    if (importer.hasPrefetchErrors() ||
        !results->item(0)->text().contains(QStringLiteral("Tools")) ||
        !results->item(0)->text().contains(QStringLiteral("Nested"))) {
        qCritical() << "Incomplete menu index or incorrect breadcrumb" << results->item(0)->text();
        return 5;
    }
    qInfo().noquote() << "HUD search result:" << results->item(0)->text();
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(input, &enter);
    // Allow asynchronous D-Bus events to leave the importer before exit.
    // The harness independently checks actual fixture-side execution.
    QElapsedTimer drain;
    drain.start();
    while (drain.elapsed() < 250) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    qInfo() << "HUD search activation dispatched";
    return 0;
}

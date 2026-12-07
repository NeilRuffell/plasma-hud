// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QString>
#include <QUuid>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QRegularExpression>
#include <functional>
#include <utility>

namespace GtkMenuEndpoint
{
inline QString workerService(const QString &uuid)
{
    const QUuid id(uuid);
    if (id.isNull())
        return {};
    auto suffix = id.toString(QUuid::WithoutBraces);
    suffix.replace(QLatin1Char('-'), QLatin1Char('_'));
    return QStringLiteral("io.github.neilruffell.HudConverterTest.Window_") + suffix;
}

struct Address {
    QString service;
    QString path;
    bool valid() const { return !service.isEmpty() && !path.isEmpty(); }
};

// Bind to the worker's unique bus owner, not its reusable well-known name.
// No synchronous call or service activation in the Plasma UI process.
inline void resolve(const QString &uuid, QObject *context, std::function<void(Address)> done)
{
    const QString name = workerService(uuid);
    if (name.isEmpty()) {
        done({});
        return;
    }
    auto request = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("GetNameOwner"));
    request << name;
    auto *ownerWatcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(request, 1000), context);
    QObject::connect(ownerWatcher, &QDBusPendingCallWatcher::finished, context,
        [context, done = std::move(done)](QDBusPendingCallWatcher *finished) mutable {
        QDBusPendingReply<QString> reply = *finished;
        finished->deleteLater();
        if (reply.isError() || !reply.value().startsWith(QLatin1Char(':'))) {
            done({});
            return;
        }
        const QString owner = reply.value();
        auto pathRequest = QDBusMessage::createMethodCall(owner,
            QStringLiteral("/Converter"), QStringLiteral("io.github.neilruffell.HudConverterTest.Control"),
            QStringLiteral("MenuPath"));
        pathRequest.setAutoStartService(false);
        auto *pathWatcher = new QDBusPendingCallWatcher(
            QDBusConnection::sessionBus().asyncCall(pathRequest, 1000), context);
        QObject::connect(pathWatcher, &QDBusPendingCallWatcher::finished, context,
            [owner, done = std::move(done)](QDBusPendingCallWatcher *finishedPath) mutable {
            QDBusPendingReply<QString> pathReply = *finishedPath;
            finishedPath->deleteLater();
            static const QRegularExpression syntax(QStringLiteral("^/(?:[A-Za-z0-9_]+(?:/[A-Za-z0-9_]+)*)?$"));
            if (pathReply.isError() || !syntax.match(pathReply.value()).hasMatch()) {
                done({});
                return;
            }
            done({owner, pathReply.value()});
        });
    });
}
}

// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QString>
#include <QUuid>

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
}

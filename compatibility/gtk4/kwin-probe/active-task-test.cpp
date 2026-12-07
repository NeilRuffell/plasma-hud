// SPDX-License-Identifier: GPL-2.0-or-later
// Use the actual applet model and task model on the isolated virtual compositor.
#include "appmenumodel.h"
#include "hudsearchwidget.h"
#include <abstracttasksmodel.h>
#include <tasksmodel.h>
#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QThread>
#include <QUuid>
#include <QWidgetAction>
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

static QString windowId(const QModelIndex &index)
{
    const auto ids = index.data(TaskManager::AbstractTasksModel::WinIdList).toList();
    if (ids.size() != 1)
        return {};
    const QUuid uuid(ids.constFirst().toString());
    return uuid.isNull() ? QString{} : uuid.toString(QUuid::WithoutBraces);
}

static QModelIndex findTask(TaskManager::TasksModel *tasks, const QString &uuid, const QModelIndex &parent = {})
{
    for (int row = 0; row < tasks->rowCount(parent); ++row) {
        const auto index = tasks->index(row, 0, parent);
        if (tasks->rowCount(index)) {
            const auto child = findTask(tasks, uuid, index);
            if (child.isValid())
                return child;
        } else if (windowId(index) == uuid) {
            return index;
        }
    }
    return {};
}

static QAction *rootAction(AppMenuModel &model)
{
    return model.data(QModelIndex(), AppMenuModel::ActionRole).value<QAction *>();
}

static HudSearchWidget *searchWidget(AppMenuModel &model)
{
    for (int row = 0; row < model.rowCount(); ++row) {
        auto *action = model.data(model.index(row, 0), AppMenuModel::ActionRole).value<QAction *>();
        if (!model.isSearchAction(action) || !action->menu())
            continue;
        for (auto *child : action->menu()->actions()) {
            if (auto *widgetAction = qobject_cast<QWidgetAction *>(child))
                return qobject_cast<HudSearchWidget *>(widgetAction->defaultWidget());
        }
    }
    return nullptr;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 3 || !KWindowSystem::isPlatformWayland())
        return 64;
    AppMenuModel model;
    auto *tasks = model.findChild<TaskManager::TasksModel *>();
    if (!tasks)
        return 1;
    if (!waitFor([&] {
        return findTask(tasks, args.at(1)).isValid() && findTask(tasks, args.at(2)).isValid();
    })) {
        qCritical() << "Task model did not expose both verified window UUIDs";
        return 2;
    }
    QPointer<QAction> previous;
    for (int i = 1; i <= 2; ++i) {
        const auto uuid = args.at(i);
        const auto task = findTask(tasks, uuid);
        if (!task.isValid())
            return 3;
        tasks->requestActivate(task);
        if (!waitFor([&] {
            return windowId(tasks->activeTask()) == uuid && model.menuAvailable() &&
                rootAction(model) && (!previous || rootAction(model) != previous.data());
        })) {
            qCritical() << "Active-window menu selection failed" << uuid
                        << "actual active" << windowId(tasks->activeTask());
            return 4;
        }
        auto *widget = searchWidget(model);
        if (!widget)
            return 5;
        auto *input = widget->findChild<QLineEdit *>(QStringLiteral("hudSearchInput"));
        auto *results = widget->findChild<QListWidget *>(QStringLiteral("hudSearchResults"));
        if (!input || !results)
            return 6;
        input->setText(QStringLiteral("execute fixture command"));
        if (!waitFor([&] { return results->count() == 1; })) {
            qCritical() << "Active task menu did not yield a searchable command" << uuid;
            return 7;
        }
        if (windowId(tasks->activeTask()) != uuid)
            return 8;
        qInfo().noquote() << "Active task" << uuid << "HUD result:" << results->item(0)->text();
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(input, &enter);
        previous = rootAction(model);
        // Preserve the current importer until its async action event is sent.
        QElapsedTimer drain;
        drain.start();
        while (drain.elapsed() < 300) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(2);
        }
    }
    qInfo() << "PASS: actual AppMenuModel followed both active Wayland tasks";
    return 0;
}

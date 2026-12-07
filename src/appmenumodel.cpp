/*
    SPDX-FileCopyrightText: 2016 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2016 Chinmoy Ranjan Pradhan <chinmoyrp65@gmail.com>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "appmenumodel.h"
#include "hudsearchwidget.h"
#include "gtkmenuendpoint.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusServiceWatcher>
#include <QGuiApplication>
#include <QMenu>

// Includes for the menu search.
#include <KLocalizedString>
#include <QWidgetAction>
#include <QTimer>
#include <algorithm>

#include <abstracttasksmodel.h>
#include <dbusmenuimporter.h>

class KDBusMenuImporter : public DBusMenuImporter
{
public:
    KDBusMenuImporter(const QString &service, const QString &path)
        : DBusMenuImporter(service, path)
    {
    }

protected:
    QIcon iconForName(const QString &name) override
    {
        return QIcon::fromTheme(name);
    }
};

AppMenuModel::AppMenuModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_tasksModel(new TaskManager::TasksModel(this))
    , m_serviceWatcher(new QDBusServiceWatcher(this))
{
    m_tasksModel->setFilterByScreen(!m_allScreens);
    connect(m_tasksModel, &TaskManager::TasksModel::activeTaskChanged, this, &AppMenuModel::onActiveWindowChanged);
    connect(m_tasksModel,
            &TaskManager::TasksModel::dataChanged,
            [this](const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles = QList<int>()) {
                Q_UNUSED(topLeft)
                Q_UNUSED(bottomRight)
                if (roles.contains(TaskManager::AbstractTasksModel::ApplicationMenuObjectPath)
                    || roles.contains(TaskManager::AbstractTasksModel::ApplicationMenuServiceName)
                    || roles.contains(TaskManager::AbstractTasksModel::WinIdList) || roles.isEmpty()) {
                    onActiveWindowChanged();
                }
            });
    connect(m_tasksModel, &TaskManager::TasksModel::activityChanged, this, &AppMenuModel::onActiveWindowChanged);
    connect(m_tasksModel, &TaskManager::TasksModel::virtualDesktopChanged, this, &AppMenuModel::onActiveWindowChanged);
    connect(m_tasksModel, &TaskManager::TasksModel::countChanged, this, &AppMenuModel::onActiveWindowChanged);
    connect(m_tasksModel, &TaskManager::TasksModel::screenGeometryChanged, this, &AppMenuModel::screenGeometryChanged);

    connect(this, &AppMenuModel::modelNeedsUpdate, this, [this] {
        if (!m_updatePending) {
            m_updatePending = true;
            QMetaObject::invokeMethod(this, "update", Qt::QueuedConnection);
        }
    });

    m_serviceWatcher->setConnection(QDBusConnection::sessionBus());
    // if our current DBus connection gets lost, close the menu
    // we'll select the new menu when the focus changes
    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &serviceName) {
        if (serviceName == m_serviceName) {
            clearSearch();
            m_importer.reset();
            m_menu = nullptr;
            m_serviceName.clear();
            m_menuObjectPath.clear();
            setMenuAvailable(false);
            setVisible(false);
            Q_EMIT modelNeedsUpdate();
        }
    });

    // X11 has funky menu behaviour that prevents this from working properly.
    if (KWindowSystem::isPlatformWayland()) {
        m_searchAction = new QAction(this);
        m_searchAction->setText(i18n("Search"));
        m_searchAction->setObjectName(QStringLiteral("appmenu"));

        m_searchMenu.reset(new QMenu);
        auto *searchAction = new QWidgetAction(m_searchMenu.get());
        auto *widget = new HudSearchWidget;
        m_searchWidget = widget;
        searchAction->setDefaultWidget(widget);
        m_searchMenu->addAction(searchAction);
        m_searchAction->setMenu(m_searchMenu.get());
        connect(widget, &HudSearchWidget::actionChosen, m_searchMenu.get(), &QMenu::hide);
        connect(widget, &HudSearchWidget::dismissed, m_searchMenu.get(), &QMenu::hide);
        connect(this, &AppMenuModel::modelNeedsUpdate, this, &AppMenuModel::scheduleSearchRefresh);
        connect(m_searchMenu.get(), &QMenu::aboutToShow, this, [this] {
            if (m_importer) {
                m_importer->prefetchMenuTree();
            }
            scheduleSearchRefresh();
            QTimer::singleShot(0, this, [this] {
                if (m_searchWidget && m_searchMenu->isVisible()) {
                    m_searchWidget->focusSearch();
                }
            });
        });
        auto *fallbackTimer = new QTimer(this);
        fallbackTimer->setInterval(500);
        connect(fallbackTimer, &QTimer::timeout, this, [this] {
            if (!m_gtkWindowUuid.isEmpty())
                onActiveWindowChanged();
        });
        fallbackTimer->start();
        connect(this, &AppMenuModel::containmentStatusChanged, this, &AppMenuModel::onActiveWindowChanged);
    }
    onActiveWindowChanged();
}

AppMenuModel::~AppMenuModel() = default;

bool AppMenuModel::menuAvailable() const
{
    return m_menuAvailable;
}

void AppMenuModel::setMenuAvailable(bool set)
{
    if (m_menuAvailable != set) {
        m_menuAvailable = set;
        setVisible(true);
        Q_EMIT menuAvailableChanged();
    }
}

bool AppMenuModel::allScreens() const
{
    return m_allScreens;
}

void AppMenuModel::setallScreens(bool allScreens)
{
    if (m_allScreens == allScreens) {
        return;
    }

    m_allScreens = allScreens;
    m_tasksModel->setFilterByScreen(!m_allScreens);
    Q_EMIT allScreensChanged();
}

bool AppMenuModel::visible() const
{
    return m_visible;
}

void AppMenuModel::setVisible(bool visible)
{
    if (m_visible != visible) {
        m_visible = visible;
        Q_EMIT visibleChanged();
    }
}

QRect AppMenuModel::screenGeometry() const
{
    return m_tasksModel->screenGeometry();
}

void AppMenuModel::setScreenGeometry(QRect geometry)
{
    m_tasksModel->setScreenGeometry(geometry);
}

int AppMenuModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    if (!m_menuAvailable || !m_menu) {
        return 0;
    }

    return m_menu->actions().count() + (m_searchAction ? 1 : 0);
}

void AppMenuModel::clearSearch()
{
    if (m_searchWidget) {
        m_searchWidget->setMenuRoot(nullptr);
        m_searchWidget->clearQuery();
    }
}

void AppMenuModel::configureSearchPopup(const QSize &availableSize)
{
    if (m_searchWidget) {
        m_searchWidget->setAvailableSize(availableSize);
    }
}

void AppMenuModel::scheduleSearchRefresh()
{
    if (m_searchRefreshPending) {
        return;
    }
    m_searchRefreshPending = true;
    QTimer::singleShot(0, this, [this] {
        m_searchRefreshPending = false;
        if (m_searchWidget) {
            m_searchWidget->setIndexingState(m_importer && m_importer->isPrefetching(),
                                            m_importer && m_importer->hasPrefetchErrors());
            m_searchWidget->setMenuRoot(m_menuAvailable ? m_menu.data() : nullptr);
        }
    });
}

void AppMenuModel::update()
{
    beginResetModel();
    endResetModel();
    m_updatePending = false;
}

void AppMenuModel::onActiveWindowChanged()
{
    // Do not change active window when panel gets focus
    // See ShellCorona::init() in shell/shellcorona.cpp
    if (m_containmentStatus == Plasma::Types::AcceptingInputStatus) {
        return;
    }

    const QModelIndex activeTaskIndex = m_tasksModel->activeTask();
    const QString objectPath = m_tasksModel->data(activeTaskIndex, TaskManager::AbstractTasksModel::ApplicationMenuObjectPath).toString();
    const QString serviceName = m_tasksModel->data(activeTaskIndex, TaskManager::AbstractTasksModel::ApplicationMenuServiceName).toString();
    // The existing KDE endpoint always wins. Native GTK shell fallback is
    // available only on Wayland and only for a single actual task UUID.
    QString uuid;
    if (KWindowSystem::isPlatformWayland() && (serviceName.isEmpty() || objectPath.isEmpty())) {
        const auto ids = m_tasksModel->data(activeTaskIndex, TaskManager::AbstractTasksModel::WinIdList).toList();
        if (ids.size() == 1) {
            const QUuid id(ids.constFirst().toString());
            if (!id.isNull())
                uuid = id.toString(QUuid::WithoutBraces);
        }
    }
    if (uuid != m_gtkWindowUuid) {
        m_gtkWindowUuid = uuid;
        ++m_gtkLookupGeneration;
        m_gtkLookupPending = false;
        // Do not retain the old application's menu during a pending lookup.
        if (!uuid.isEmpty())
            updateApplicationMenu({}, {});
    }
    if (uuid.isEmpty()) {
        updateApplicationMenu(serviceName, objectPath);
        return;
    }
    if (m_gtkLookupPending)
        return;
    m_gtkLookupPending = true;
    const auto generation = m_gtkLookupGeneration;
    GtkMenuEndpoint::resolve(uuid, this, [this, generation](GtkMenuEndpoint::Address address) {
        if (generation != m_gtkLookupGeneration)
            return;
        m_gtkLookupPending = false;
        if (m_containmentStatus == Plasma::Types::AcceptingInputStatus)
            return;
        updateApplicationMenu(address.service, address.path);
    });
}

QHash<int, QByteArray> AppMenuModel::roleNames() const
{
    QHash<int, QByteArray> roleNames;
    roleNames[MenuRole] = QByteArrayLiteral("activeMenu");
    roleNames[ActionRole] = QByteArrayLiteral("activeActions");
    return roleNames;
}

QVariant AppMenuModel::data(const QModelIndex &index, int role) const
{
    if (!m_menuAvailable || !m_menu) {
        return {};
    }

    if (!index.isValid()) {
        if (role == MenuRole) {
            return QString();
        } else if (role == ActionRole) {
            return QVariant::fromValue(m_menu->menuAction());
        }
    }

    const auto actions = m_menu->actions();
    const int row = index.row();
    if (row == actions.count() && m_searchAction) {
        if (role == MenuRole) {
            return m_searchAction->text();
        } else if (role == ActionRole) {
            return QVariant::fromValue(m_searchAction.data());
        }
    }
    if (row >= actions.count()) {
        return {};
    }

    if (role == MenuRole) { // TODO this should be Qt::DisplayRole
        return actions.at(row)->text();
    } else if (role == ActionRole) {
        return QVariant::fromValue(actions.at(row));
    }

    return {};
}

void AppMenuModel::updateApplicationMenu(const QString &serviceName, const QString &menuObjectPath)
{
    if (m_serviceName == serviceName && m_menuObjectPath == menuObjectPath) {
        // LayoutUpdated and ItemsPropertiesUpdated maintain the existing endpoint.
        return;
    }

    // Keep the query while the same menu retains focus; clear only when its identity changes.
    clearSearch();
    if (m_searchMenu && m_searchMenu->isVisible()) {
        m_searchMenu->hide();
    }
    m_menu = nullptr;
    setMenuAvailable(false);

    if (serviceName.isEmpty() || menuObjectPath.isEmpty()) {
        setMenuAvailable(false);
        setVisible(false);

        m_serviceName = QString();
        m_menuObjectPath = QString();
        m_serviceWatcher->setWatchedServices({});
        m_importer.reset();
    } else {
        m_serviceName = serviceName;
        m_menuObjectPath = menuObjectPath;
        m_serviceWatcher->setWatchedServices(QStringList({m_serviceName}));

        m_importer = std::make_unique<KDBusMenuImporter>(serviceName, menuObjectPath);
        QMetaObject::invokeMethod(m_importer.get(), "updateMenu", Qt::QueuedConnection);
        connect(m_importer.get(), &DBusMenuImporter::searchContentsChanged, this, &AppMenuModel::scheduleSearchRefresh);
        connect(m_importer.get(), &DBusMenuImporter::prefetchStateChanged, this, &AppMenuModel::scheduleSearchRefresh);

        connect(m_importer.get(), &DBusMenuImporter::menuUpdated, this, [=, this](QMenu *menu) {
            m_menu = m_importer->menu();
            if (m_menu.isNull()) {
                return;
            }
            if (menu != m_menu) {
                scheduleSearchRefresh();
                return;
            }

            if (m_menu->isEmpty()) {
                // naughty apps may pretend to have a menu but then don't actually give us one.
                // let's disable it in that case
                setMenuAvailable(false);
                return;
            } else {
                // if it somehow comes later, make it available again
                setMenuAvailable(true);
            }

            // Prepare all reachable submenus asynchronously, including lazy menus.
            m_importer->prefetchMenuTree();
            const auto actions = m_menu->actions();
            for (QAction *a : actions) {
                if (a->property("_hud_panel_connected").toBool()) {
                    continue;
                }
                a->setProperty("_hud_panel_connected", true);
                // signal dataChanged when the action changes
                connect(a, &QAction::changed, this, [this, a] {
                    if (m_menuAvailable && m_menu) {
                        const int actionIdx = m_menu->actions().indexOf(a);
                        if (actionIdx > -1) {
                            const QModelIndex modelIdx = index(actionIdx, 0);
                            Q_EMIT dataChanged(modelIdx, modelIdx);
                        }
                    }
                });

                connect(a, &QAction::destroyed, this, &AppMenuModel::modelNeedsUpdate);

                // Recursive preparation is owned by the importer.
            }

            setMenuAvailable(true);
            Q_EMIT modelNeedsUpdate();
        });

        connect(m_importer.get(), &DBusMenuImporter::actionActivationRequested, this, [this](QAction *action) {
            // TODO submenus
            if (!m_menuAvailable || !m_menu) {
                return;
            }

            const auto actions = m_menu->actions();
            auto it = std::ranges::find(actions, action);
            if (it != actions.end()) {
                Q_EMIT requestActivateIndex(it - actions.begin());
            }
        });

        setVisible(true);
        Q_EMIT modelNeedsUpdate();
    }
}

#include "moc_appmenumodel.cpp"

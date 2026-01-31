#pragma once

#include <KRunner/AbstractRunner>
#include <QDBusArgument>
#include <QMutex>
#include <QWindow>

struct MenuItem {
    int id;
    QString label;
    QString path; // "File > Save As..."
    QString iconName;
};

class AppMenuRunner : public KRunner::AbstractRunner
{
    Q_OBJECT

public:
    AppMenuRunner(QObject *parent, const KPluginMetaData &metadata);
    ~AppMenuRunner() override;

    void match(KRunner::RunnerContext &context) override;
    void run(const KRunner::RunnerContext &context, const KRunner::QueryMatch &match) override;

private Q_SLOTS:
    void onActiveWindowChangedX11(WId id);

public Q_SLOTS:
    void activeWindowChanged(int pid);

private:
    struct MenuService {
        QString serviceName;
        QString objectPath;
    };

    void initX11();
    void initWayland();

    MenuService getMenuForWindowX11(WId windowId);
    MenuService findMenuForPid(uint pid);
    QList<MenuItem> getMenuItems(const QString &service, const QString &path);
    void flattenMenu(const QDBusArgument &arg, const QString &parentPath, QList<MenuItem> &items);

    QMutex m_mutex;
    // X11
    WId m_lastRealWindow = 0;
    // Wayland
    MenuService m_cachedService;
    int m_kwinScriptId = -1;
};

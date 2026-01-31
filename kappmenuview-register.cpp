#include <QCoreApplication>
#include <QDBusConnection>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.kappmenuview"));
    return app.exec();
}

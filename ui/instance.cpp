#include "identity.hpp"
#include "instance.hpp"

#include <KDBusService>
#include <KWindowSystem>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QWidget>

namespace vocum {

KDBusService *claimGuiInstance() {
    if (!QDBusConnection::sessionBus().isConnected()) return nullptr;
    return new KDBusService(KDBusService::Unique, QCoreApplication::instance());
}

void connectGuiActivation(KDBusService *service, QWidget &panel) {
    if (!service) return;
    QObject::connect(service, &KDBusService::activateRequested, &panel,
                     [&panel](const QStringList &arguments, const QString &) {
        if (arguments.contains("--login") || arguments.contains("--login-filter") ||
            arguments.contains(loginFlag(true)) || arguments.contains(loginFlag(false))) return;
        if (panel.isMinimized()) panel.showNormal();
        else panel.show();
        KWindowSystem::updateStartupId(panel.windowHandle());
        panel.raise();
        KWindowSystem::activateWindow(panel.windowHandle());
    });
}

}

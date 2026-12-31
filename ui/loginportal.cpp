#include "identity.hpp"
#include "loginportal.hpp"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QSettings>
#include <QUuid>
#include <utility>

namespace vocum {
namespace {
constexpr auto service = "org.freedesktop.portal.Desktop";
constexpr auto portal = "/org/freedesktop/portal/desktop";
constexpr auto requestInterface = "org.freedesktop.portal.Request";
}

LoginPortalRequest::LoginPortalRequest(LoginMode mode, QObject *parent, std::function<void(QString)> finished)
    : QObject(parent), mode_(mode), finished_(std::move(finished)) {}

bool LoginPortalRequest::listen(const QString &path) {
    auto bus = QDBusConnection::sessionBus();
    if (!requestPath_.isEmpty())
        bus.disconnect(service, requestPath_, requestInterface, "Response", this, SLOT(response(uint,QVariantMap)));
    requestPath_ = path;
    return bus.connect(service, path, requestInterface, "Response", this, SLOT(response(uint,QVariantMap)));
}

void LoginPortalRequest::start() {
    auto bus = QDBusConnection::sessionBus();
    // Subscribe before making the call. A portal may respond immediately for an existing grant.
    const QString sender = bus.baseService().mid(1).replace('.', '_');
    const QString token = "vocum_" + QUuid::createUuid().toString(QUuid::Id128);
    if (!bus.isConnected() || !listen(QString("%1/request/%2/%3").arg(portal, sender, token))) {
        finish("Could not reach the desktop portal to change the login setting.");
        return;
    }
    auto *serviceWatcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForUnregistration, this);
    connect(serviceWatcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        finish("The desktop portal closed before confirming the login setting.");
    });
    const bool autostart = mode_ != LoginMode::Off;
    QVariantMap options{{"handle_token", token}, {"autostart", autostart},
                        {"reason", "Apply the Vocum startup preference for your desktop session."}};
    if (autostart)
        options.insert("commandline", QStringList{"vocum", loginFlag(mode_ == LoginMode::Filter)});
    auto method = QDBusMessage::createMethodCall(service, portal, "org.freedesktop.portal.Background", "RequestBackground");
    method << QString() << options;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(method), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (!finished_) return;
        if (reply.isError()) {
            finish("Could not change login startup through the desktop portal. " + reply.error().message());
        } else if (reply.value().path() != requestPath_ && !listen(reply.value().path())) {
            finish("Could not receive the login setting from the desktop portal.");
        }
    });
}

void LoginPortalRequest::response(uint code, const QVariantMap &results) {
    if (!finished_) return;
    const bool enabled = mode_ != LoginMode::Off;
    if (code != 0 || !results.contains("autostart") || results.value("autostart").toBool() != enabled) {
        finish("The desktop portal did not approve this change to login startup.");
        return;
    }
    QSettings().setValue("portalLoginMode", int(mode_));
    finish({});
}

void LoginPortalRequest::finish(const QString &error) {
    auto callback = std::move(finished_);
    deleteLater();
    if (callback) callback(error);
}
}

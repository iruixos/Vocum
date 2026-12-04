#pragma once

#include "autostart.hpp"
#include <QObject>
#include <QVariantMap>

namespace vocum {

class LoginPortalRequest final : public QObject {
    Q_OBJECT
public:
    LoginPortalRequest(LoginMode mode, QObject *parent, std::function<void(QString)> finished);
    void start();

private slots:
    void response(uint code, const QVariantMap &results);

private:
    bool listen(const QString &path);
    void finish(const QString &error);
    LoginMode mode_;
    std::function<void(QString)> finished_;
    QString requestPath_;
};

}

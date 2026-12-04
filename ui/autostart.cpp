#include "autostart.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace vocum {
namespace {
QString entryPath() {
    const auto config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return config.isEmpty() ? QString{} : QDir(config).filePath("autostart/vocum-login.desktop");
}
}

LoginMode loginMode() {
    const QString path = entryPath();
    if (!QFileInfo::exists(path)) return LoginMode::Off;
    QSettings entry(path, QSettings::IniFormat);
    entry.beginGroup("Desktop Entry");
    if (entry.value("Hidden", false).toBool()) return LoginMode::Off;
    const QString command = entry.value("Exec").toString();
    if (command == "vocum --login-filter") return LoginMode::Filter;
    if (command == "vocum --login") return LoginMode::Open;
    return LoginMode::Off;
}

bool setLoginMode(LoginMode mode, QString &error) {
    error.clear();
    const QString path = entryPath();
    if (path.isEmpty()) {
        error = "Could not locate your desktop configuration directory.";
        return false;
    }
    const QFileInfo info(path);
    if (mode == LoginMode::Off) {
        if (!info.exists() && !info.isSymLink()) return true;
        QFile file(path);
        if (file.remove()) return true;
        error = QString("Could not remove %1. %2").arg(path, file.errorString());
        return false;
    }
    if (!QDir().mkpath(info.absolutePath())) {
        error = QString("Could not create %1. Check the directory permissions.").arg(info.absolutePath());
        return false;
    }

    QByteArray contents = "[Desktop Entry]\nType=Application\nName=Vocum\nIcon=vocum\n"
                          "Terminal=false\nTryExec=vocum\nExec=";
    contents += mode == LoginMode::Filter ? "vocum --login-filter\n" : "vocum --login\n";
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size() && file.commit())
        return true;
    error = QString("Could not save %1. %2").arg(path, file.errorString());
    return false;
}

}

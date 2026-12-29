#include "autostart.hpp"
#include "identity.hpp"
#include "loginportal.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <utility>

namespace vocum {
namespace {
QString entryPath(bool preview = beta) {
    const auto config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return config.isEmpty() ? QString{} : QDir(config).filePath(preview ? "autostart/vocum-beta-login.desktop"
                                                                      : "autostart/vocum-login.desktop");
}

QString desktopValue(QString value) {
    value.replace('\\', "\\\\");
    value.replace('\t', "\\t");
    value.replace('\n', "\\n");
    value.replace('\r', "\\r");
    return value;
}

QString quotedExecutable(const QString &path) {
    QString argument = path;
    argument.replace('\\', "\\\\");
    argument.replace('"', "\\\"");
    argument.replace('`', "\\`");
    argument.replace('$', "\\$");
    argument.replace('%', "%%");
    return desktopValue('"' + argument + '"');
}

QByteArray launcher(bool preview) {
    QFile file(entryPath(preview));
    if (!file.open(QIODevice::ReadOnly) || file.size() > 65536) return {};
    return file.readAll();
}

bool targetsThisCopy(const QByteArray& data) {
    const auto image = qEnvironmentVariable("APPIMAGE");
    const auto binary = image.isEmpty() ? QCoreApplication::applicationFilePath() : image;
    for (const auto& line : data.split('\n')) {
        if (line.startsWith("TryExec=")) {
            const auto path = QString::fromUtf8(line.mid(8).trimmed());
            if (path == desktopValue(binary) || QFileInfo(path) == QFileInfo(binary)) return true;
        }
        if (line.startsWith("Exec=") && (line.contains(quotedExecutable(binary).toUtf8()) ||
            line.startsWith("Exec=" + binary.toUtf8() + ' ') ||
            (image.isEmpty() && line.startsWith("Exec=vocum ")))) return true;
    }
    return false;
}
}

bool allowLegacyFilterLogin() {
    // An old --login-filter carries no channel. Never let a stale launcher
    // for the other profile start this copy's saved microphone.
    if (inVocumFlatpak()) return loginMode() == LoginMode::Filter;
    const auto other = launcher(!beta);
    return !other.contains(" --login-filter\n") || !targetsThisCopy(other);
}

void bindLegacyLogin() {
    // Restrict migration to our own generated line for this exact executable.
    // Preserve other copies, hidden/custom entries, and unrelated fields.
    if (inVocumFlatpak() || QFileInfo(entryPath()).isSymLink() || loginMode() != LoginMode::Filter) return;
    auto data = launcher(beta);
    const QByteArray marker = " --login-filter\nX-Vocum-LoginMode=filter\n";
    if (data.count(marker) != 1 || !data.contains("\nName=" + appTitle().toUtf8() + "\n") ||
        !targetsThisCopy(data)) return;
    data.replace(marker, " " + loginFlag(true).toUtf8() + "\nX-Vocum-LoginMode=filter\n");
    QSaveFile file(entryPath());
    if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size()) file.commit();
}

bool inVocumFlatpak() {
    return qgetenv("FLATPAK_ID") == flatpakId;
}

LoginMode loginMode() {
    if (inVocumFlatpak()) {
        const int value = QSettings().value("portalLoginMode", int(LoginMode::Off)).toInt();
        if (value == int(LoginMode::Filter)) return LoginMode::Filter;
        if (value == int(LoginMode::Open)) return LoginMode::Open;
        return LoginMode::Off;
    }
    const QString path = entryPath();
    if (!QFileInfo::exists(path)) return LoginMode::Off;
    QSettings entry(path, QSettings::IniFormat);
    entry.beginGroup("Desktop Entry");
    if (entry.value("Hidden", false).toBool()) return LoginMode::Off;
    const QString saved = entry.value("X-Vocum-LoginMode").toString();
    if (saved == "filter") return LoginMode::Filter;
    if (saved == "open") return LoginMode::Open;
    const QString command = entry.value("Exec").toString();
    if (command == "vocum --login-filter") return LoginMode::Filter;
    if (command == "vocum --login") return LoginMode::Open;
    return LoginMode::Off;
}

static bool writeDesktopEntry(LoginMode mode, QString &error) {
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

    const QString image = qEnvironmentVariable("APPIMAGE");
    const auto pathToBinary = QCoreApplication::applicationFilePath();
    QString executable = quotedExecutable(pathToBinary);
    QString check = desktopValue(pathToBinary);
    if (!image.isEmpty()) {
        if (!QDir::isAbsolutePath(image)) {
            error = "The AppImage path must be absolute to start Vocum at login.";
            return false;
        }
        check = desktopValue(image);
        // Some launchers check argv[0] before expanding literal percent signs.
        executable = QStringLiteral("/usr/bin/env -- ") + quotedExecutable(image);
        if (qgetenv("VOCUM_APPIMAGE_EXTRACTED") == "1")
            executable += " --appimage-extract-and-run";
    }
    QByteArray contents = "[Desktop Entry]\nType=Application\nName=" + appTitle().toUtf8() + "\nIcon=vocum\nTerminal=false\n";
    contents += "TryExec=" + check.toUtf8() + "\nExec=" + executable.toUtf8();
    contents += " " + loginFlag(mode == LoginMode::Filter).toUtf8();
    contents += mode == LoginMode::Filter ? "\nX-Vocum-LoginMode=filter\n" : "\nX-Vocum-LoginMode=open\n";
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size() && file.commit())
        return true;
    error = QString("Could not save %1. %2").arg(path, file.errorString());
    return false;
}

void requestLoginMode(LoginMode mode, QObject *parent, std::function<void(QString)> finished) {
    if (inVocumFlatpak()) {
        (new LoginPortalRequest(mode, parent, std::move(finished)))->start();
    } else {
        QString error;
        writeDesktopEntry(mode, error);
        finished(error);
    }
}

}

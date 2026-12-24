#pragma once

#include "theme.hpp"
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <functional>

class QDialog;
class QSettings;
class QSocketNotifier;

namespace vocum {

class UpdateDialog;
class VersionButton;

struct UpdatePreferences {
    bool automatic = false, previews = false;
    int interval = 6;
    bool operator==(const UpdatePreferences &) const = default;
};

// The GUI can request a check or approve one specific, verified download.
// The AppImage's supervisor owns the network, staging and replacement.
class Updates final : public QObject {
public:
    Updates(QWidget *panel, QSettings &settings, Theme theme, std::function<void(bool)> restart);
    ~Updates() override;
    QWidget *button() const;
    void setTheme(Theme theme);
    void setFiltering(bool active);
    void open();
    UpdatePreferences preferences() const;
    bool preferencesAvailable() const;
    bool channelAvailable() const;
    bool setPreferences(const UpdatePreferences &choices);

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    enum class State { Idle, Checking, Downloading, Current, Ready, Installing, Error };
    bool attach();
    void disconnectChannel();
    void send(const QJsonObject &message);
    void readMessages();
    bool receive(const QJsonObject &message);
    void savePreferences(bool channelChanged);
    void schedule();
    void check();
    void browse(bool refresh);
    void endBrowse();
    bool receiveVersions(const QJsonObject &message);
    void prepareVersion();
    void install();
    void render();
    void presentNotice();
    void showResult(const QString &result);

    QWidget *panel_;
    QSettings &settings_;
    std::function<void(bool)> restart_;
    VersionButton *button_;
    UpdateDialog *dialog_;
    QPointer<QDialog> result_;
    QTimer startup_, periodic_, notice_;
    int reader_ = -1, writer_ = -1;
    QSocketNotifier *notifier_ = nullptr;
    QByteArray buffer_;
    QString installed_, candidate_, digest_, detail_;
    QJsonObject selection_;
    QString listWarning_, downloadingId_;
    bool browsing_ = false, listing_ = false, resumeStartup_ = false;
    State state_ = State::Idle;
    bool connected_ = false, supported_ = false, preview_ = false;
    bool filtering_ = false, canResume_ = false, resume_ = false, pendingNotice_ = false;
};

}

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

class UpdateView;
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
    Updates(QWidget *panel, QSettings &settings, Theme theme, std::function<QDialog *()> openPage,
            std::function<void(bool)> restart);
    ~Updates() override;
    QWidget *button() const;
    void setTheme(Theme theme);
    void setSession(bool filtering, bool starting);
    void open();
    QWidget *edit(QDialog *owner, std::function<bool()> hasOtherEdits);
    void resetPreferences();
    bool installing() const { return state_ == State::Installing; }

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    enum class State { Idle, Checking, Downloading, Current, Ready, Installing, Error };
    bool attach();
    void disconnectChannel();
    void send(const QJsonObject &message);
    void readMessages();
    bool receive(const QJsonObject &message);
    UpdatePreferences choices() const;
    void finishEditing(bool accepted);
    void discardMismatchedOffer();
    State visibleState() const;
    void schedule();
    void check();
    void browse(bool refresh);
    void endBrowse();
    bool receiveVersions(const QJsonObject &message);
    void prepareVersion();
    void install();
    QJsonObject verity;
    void render();
    void presentNotice();
    void present(QDialog *owner);

    QWidget *panel_;
    QSettings &settings_;
    std::function<QDialog *()> openPage_;
    std::function<void(bool)> restart_;
    std::function<bool()> hasOtherEdits_;
    UpdatePreferences saved_, independent_;
    void applySync(const QJsonObject &message);
    bool requestedPreviews_ = false;
    VersionButton *button_;
    UpdateView *view_;
    QPointer<QDialog> editor_, result_;
    QString pendingResult_;
    bool starting_ = false;
    QTimer startup_, periodic_, notice_;
    int reader_ = -1, writer_ = -1;
    QSocketNotifier *notifier_ = nullptr;
    QByteArray buffer_;
    QString installed_, candidate_, digest_, detail_;
    QJsonObject selection_;
    QString listWarning_, downloadingId_;
    bool browsing_ = false, listing_ = false, resumeStartup_ = false, deferred_ = false;
    State state_ = State::Idle;
    bool connected_ = false, supported_ = false, preview_ = false;
    bool filtering_ = false, canResume_ = false, resume_ = false, pendingNotice_ = false;
};

}

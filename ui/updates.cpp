#include "updates.hpp"
#include "update_view.hpp"
#include "autostart.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QJsonDocument>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalBlocker>
#include <QSocketNotifier>
#include <QUrl>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace vocum {
namespace {

const char automaticKey[] = "updates/automatic";
const char intervalKey[] = "updates/intervalHours";
const char previewKey[] = "updates/includePrereleases";

QString failure(const QString &code) {
    if (code == "offline" || code == "feed")
        return "Couldn’t reach GitHub Releases. Check your connection and try again.";
    if (code == "limited") return "GitHub is limiting requests. Try again later.";
    if (code == "missing" || code == "signature_missing" || code == "asset_missing")
        return "The latest GitHub release is missing an update file. Try again later.";
    if (code == "edition") return "This release has no update for your AppImage edition.";
    if (code == "expired") return "The signed update information expired. Check your clock or open releases.";
    if (code == "openssl") return "Install OpenSSL 3 to verify signed updates.";
    if (code == "busy") return "Another copy is using this AppImage. Close it and try again.";
    if (code == "space") return "Free up space on the drive containing Vocum and try again.";
    if (code == "manual" || code == "storage")
        return "Vocum needs a writable AppImage in a folder you own. Check permissions and available disk space.";
    if (code == "changed") return "The AppImage or its folder changed. Reopen Vocum and try again.";
    if (code == "incompatible") return "The new AppImage couldn’t start on this computer. Your copy is unchanged.";
    if (code == "failed") return "This build failed to start previously. Vocum will wait for a newer build.";
    if (code == "corrupt") return "The download failed its integrity check. Your copy is unchanged.";
    return "Vocum couldn’t verify this update. Your copy is unchanged.";
}

QString manualGuidance() {
    if (inVocumFlatpak())
        return "Use your Flatpak software center or install a newer Vocum Flatpak bundle to update.";
    if (qEnvironmentVariableIsSet("APPIMAGE"))
        return "Use a writable AppImage in a folder only you can modify. Automatic updates also need Python 3.10+ and OpenSSL 3.";
    return "Update with your package manager or install a newer build. In-app updates are available in Vocum AppImages.";
}

QString revision(int number) {
    return number > 1 ? QString(" r%1").arg(number) : QString();
}

bool preparePipe(int fd, int direction) {
    struct stat st{};
    const int flags = fcntl(fd, F_GETFL);
    return fd > 2 && flags >= 0 && (flags & O_ACCMODE) == direction &&
           fstat(fd, &st) == 0 && S_ISFIFO(st.st_mode) &&
           fcntl(fd, F_SETFD, FD_CLOEXEC) == 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

}

Updates::Updates(QWidget *panel, QSettings &settings, Theme theme, std::function<void(bool)> restart)
    : QObject(panel), panel_(panel), settings_(settings), restart_(std::move(restart)),
      button_(new VersionButton(panel)), dialog_(new UpdateDialog(panel)),
      installed_(QCoreApplication::applicationVersion()) {
    button_->setTheme(theme);
    panel->installEventFilter(this);
    dialog_->automatic->setChecked(settings_.value(automaticKey, false).toBool());
    // Only an explicit opt-in may enable previews, including after a malformed settings edit.
    dialog_->previews->setChecked(settings_.value(previewKey, false).toString() == "true");
    const auto saved = settings_.value(intervalKey, 6).toString();
    int index = dialog_->interval->findData(saved.toInt());
    if (index < 0 || saved != QString::number(saved.toInt())) index = dialog_->interval->findData(6);
    dialog_->interval->setCurrentIndex(index);
    connect(button_, &QAbstractButton::clicked, this, &Updates::open);
    connect(dialog_->automatic, &QCheckBox::toggled, this, [this] { savePreferences(false); });
    connect(dialog_->previews, &QCheckBox::toggled, this, [this] { savePreferences(true); });
    connect(dialog_->interval, &QComboBox::currentIndexChanged, this, [this] { savePreferences(false); });
    connect(dialog_->check, &QPushButton::clicked, this, &Updates::check);
    connect(dialog_->install, &QPushButton::clicked, this, &Updates::install);
    connect(dialog_->releases, &QPushButton::clicked, this, [this] {
        if (!QDesktopServices::openUrl(QUrl("https://github.com/iruixos/Vocum/releases"))) {
            dialog_->detail->setText("Open https://github.com/iruixos/Vocum/releases in your browser.");
            dialog_->fit();
        }
    });

    startup_.setObjectName("updateStartup");
    periodic_.setObjectName("updatePeriodic");
    for (auto *timer : {&startup_, &periodic_, &notice_}) {
        timer->setSingleShot(true);
        timer->setParent(this);
    }
    connect(&startup_, &QTimer::timeout, this, &Updates::check);
    connect(&periodic_, &QTimer::timeout, this, &Updates::check);
    connect(&notice_, &QTimer::timeout, this, &Updates::presentNotice);
    if (attach()) {
        notifier_ = new QSocketNotifier(reader_, QSocketNotifier::Read, this);
        connect(notifier_, &QSocketNotifier::activated, this, [this] { readMessages(); });
        // Only the primary instance entering the event loop may acknowledge a restart.
        QTimer::singleShot(0, this, [this] {
            send({{"type", "started"}, {"version", QCoreApplication::applicationVersion()}});
        });
    }
    render();
}

Updates::~Updates() {
    if (reader_ >= 0) ::close(reader_);
    if (writer_ >= 0) ::close(writer_);
}

QWidget *Updates::button() const { return button_; }
void Updates::setTheme(Theme theme) {
    button_->setTheme(theme);
    const auto icon = button_->window()->windowIcon();
    if (dialog_->windowIcon().cacheKey() != icon.cacheKey()) dialog_->setWindowIcon(icon);
    dialog_->update();
}

UpdatePreferences Updates::preferences() const {
    return {dialog_->automatic->isChecked(), dialog_->previews->isChecked(), dialog_->interval->currentData().toInt()};
}

bool Updates::preferencesAvailable() const { return supported_ && !dialog_->installing; }
bool Updates::channelAvailable() const { return preferencesAvailable() && dialog_->previews->isEnabled(); }

bool Updates::setPreferences(const UpdatePreferences &choices) {
    const auto previous = preferences();
    if (choices == previous) return true;
    const bool channelChanged = choices.previews != previous.previews;
    const int interval = dialog_->interval->findData(choices.interval);
    // A scheduled check may have started while Settings was open. Do not
    // discard its in-flight response or change channels underneath it.
    if (!preferencesAvailable() || interval < 0 || (channelChanged && !channelAvailable())) return false;
    const QSignalBlocker a(dialog_->automatic), b(dialog_->previews), c(dialog_->interval);
    dialog_->automatic->setChecked(choices.automatic);
    dialog_->previews->setChecked(choices.previews);
    dialog_->interval->setCurrentIndex(interval);
    savePreferences(channelChanged);
    return true;
}

void Updates::setFiltering(bool active) {
    if (active == filtering_) return;
    filtering_ = active;
    if (!active) {
        resume_ = false;
        dialog_->resume->setChecked(false);
    }
    if (state_ == State::Ready) render();
}

bool Updates::eventFilter(QObject *obj, QEvent *event) {
    if (obj == panel_) {
        switch (event->type()) {
        case QEvent::Show:
        case QEvent::WindowStateChange:
            button_->syncMotion();
            if (pendingNotice_) notice_.start(0);
            break;
        case QEvent::Resize:
            if (dialog_->isVisible()) dialog_->fit();
            if (result_) fitResult(result_);
            break;
        default: break;
        }
    }
    return QObject::eventFilter(obj, event);
}

void Updates::open() {
    if (result_) {
        result_->show();
        result_->raise();
        result_->activateWindow();
        return;
    }
    pendingNotice_ = false;
    if (!dialog_->isVisible()) {
        dialog_->fit();
        dialog_->show();
        dialog_->dismiss->setFocus();
    }
    dialog_->raise();
    dialog_->activateWindow();
}

void Updates::presentNotice() {
    if (!pendingNotice_ || panel_->isMinimized() || !panel_->isVisible()) return;
    if (auto *modal = QApplication::activeModalWidget(); modal && modal != dialog_) {
        notice_.start(500);
        return;
    }
    pendingNotice_ = false;
    open();
}

void Updates::showResult(const QString &result) {
    dialog_->hide();
    if (panel_->isHidden() || panel_->isMinimized()) panel_->showNormal();
    result_ = updateResult(panel_, installed_, result);
    connect(result_, &QDialog::finished, this, [this] { result_.clear(); });
    result_->show();
}

void Updates::savePreferences(bool channelChanged) {
    settings_.setValue(automaticKey, dialog_->automatic->isChecked());
    settings_.setValue(intervalKey, dialog_->interval->currentData());
    settings_.setValue(previewKey, dialog_->previews->isChecked());
    settings_.sync();
    dialog_->preferenceError->setVisible(settings_.status() != QSettings::NoError);
    if (!dialog_->automatic->isChecked()) startup_.stop();
    if (channelChanged) {
        // Never leave an offered preview installable after opting out.
        state_ = State::Idle;
        pendingNotice_ = false;
        digest_.clear();
        dialog_->resume->setChecked(false);
    }
    render();
    schedule();
}

void Updates::schedule() {
    periodic_.stop();
    const int hours = dialog_->interval->currentData().toInt();
    if (supported_ && dialog_->automatic->isChecked() && !startup_.isActive() && hours &&
        (state_ == State::Idle || state_ == State::Current || state_ == State::Error))
        periodic_.start(hours * 3600000);
}

void Updates::check() {
    if (!supported_ || (state_ != State::Idle && state_ != State::Current && state_ != State::Error)) return;
    startup_.stop();
    periodic_.stop();
    state_ = State::Checking;
    digest_.clear();
    render();
    send({{"type", "check"}, {"include_prereleases", dialog_->previews->isChecked()}});
}

void Updates::install() {
    if (!dialog_->isVisible() || !supported_ || state_ != State::Ready || digest_.isEmpty()) return;
    state_ = State::Installing;
    resume_ = filtering_ && dialog_->resume->isChecked();
    render();
    send({{"type", "install"}, {"id", digest_}, {"resume", resume_}});
}

bool Updates::attach() {
    const auto fds = qgetenv("VOCUM_UPDATE_FD").split(',');
    qunsetenv("VOCUM_UPDATE_FD");
    if (fds.size() != 2 || !qEnvironmentVariableIsSet("APPIMAGE") || inVocumFlatpak() ||
        QDir(qEnvironmentVariable("APPDIR") + "/usr/bin") != QDir(QCoreApplication::applicationDirPath()))
        return false;
    const int read = fds[0].toInt(), write = fds[1].toInt();
    if (read == write || !preparePipe(read, O_RDONLY) || !preparePipe(write, O_WRONLY)) return false;
    // If the helper exits, handle EPIPE without taking down live audio.
    std::signal(SIGPIPE, SIG_IGN);
    reader_ = read;
    writer_ = write;
    return true;
}

void Updates::disconnectChannel() {
    if (notifier_) notifier_->setEnabled(false);
    if (reader_ >= 0) ::close(reader_);
    if (writer_ >= 0) ::close(writer_);
    reader_ = writer_ = -1;
    supported_ = pendingNotice_ = false;
    startup_.stop();
    periodic_.stop();
    state_ = State::Error;
    detail_ = "The updater stopped. Reopen Vocum to check again. Your AppImage is unchanged.";
    render();
}

void Updates::send(const QJsonObject &message) {
    const auto data = QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n';
    ssize_t written;
    do { written = ::write(writer_, data.constData(), data.size()); } while (written < 0 && errno == EINTR);
    if (written != data.size()) disconnectChannel();
}

void Updates::readMessages() {
    char bytes[4096];
    while (notifier_->isEnabled()) {
        const auto size = ::read(reader_, bytes, sizeof(bytes));
        if (size < 0 && errno == EINTR) continue;
        if (size < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        if (size <= 0) return disconnectChannel();
        buffer_.append(bytes, size);
        while (notifier_->isEnabled()) {
            auto end = buffer_.indexOf('\n');
            if (end < 0 && buffer_.size() <= 4096) break;
            if (end < 0 || end > 4096) return disconnectChannel();
            const auto msg = QJsonDocument::fromJson(buffer_.first(end)).object();
            buffer_.remove(0, end + 1);
            if (!receive(msg)) return disconnectChannel();
        }
    }
}
bool Updates::receive(const QJsonObject &msg) {
    const auto type = msg["type"].toString();
    if (!connected_) {
        if (type != "hello" || !msg["supported"].isBool() || msg["revision"].toInt() < 1) return false;
        connected_ = true;
        supported_ = msg["supported"].toBool();
        installed_ += revision(msg["revision"].toInt());
        const auto result = msg["result"].toString();
        if (result == "updated" || result == "restored" || result == "unchanged") showResult(result);
        else if (supported_ && dialog_->automatic->isChecked()) startup_.start(3000);
    } else if (type == "quit" && state_ == State::Installing && !digest_.isEmpty() && msg["id"] == digest_) {
        notifier_->setEnabled(false); // The supervisor now closes its pipe and waits for our exit.
        restart_(resume_ && filtering_);
        return true;
    } else if (type == "error" && (state_ == State::Checking || state_ == State::Downloading || state_ == State::Installing)) {
        state_ = State::Error;
        detail_ = failure(msg["code"].toString());
        if (msg["code"] == "edition" && !dialog_->previews->isChecked())
            detail_ = "The latest stable release has no build for this edition. Enable Include pre-releases to check for betas.";
        dialog_->resume->setChecked(false);
    } else if (state_ == State::Checking || state_ == State::Downloading) {
        if (type == "checking") return true;
        if (type == "progress") {
            const qint64 received = msg["received"].toInteger(), total = msg["total"].toInteger();
            if (received <= 0 || received > total || total > 512 * 1024 * 1024) return false;
            state_ = State::Downloading;
            dialog_->progress->setValue(int(100 * received / total));
            detail_ = received == total ? "Verifying the downloaded AppImage…" :
                      QString("%1%  ·  %2 of %3 MiB").arg(dialog_->progress->value())
                          .arg(received / 1048576., 0, 'f', 1).arg(total / 1048576., 0, 'f', 1);
        } else if (type == "ready") {
            static const QRegularExpression version(R"(^\d{1,9}\.\d{1,9}\.\d{1,9}(?:-?(?:alpha|beta|rc)\.?\d{1,9})?\z)");
            static const QRegularExpression hash(R"(^[0-9a-f]{64}\z)");
            preview_ = msg["prerelease"].toBool();
            digest_ = msg["id"].toString();
            const auto number = msg["version"].toString();
            const int build = msg["revision"].toInt();
            if (!msg["prerelease"].isBool() || (preview_ && !dialog_->previews->isChecked()) ||
                !version.match(number).hasMatch() || build < 1 || !hash.match(digest_).hasMatch()) return false;
            candidate_ = number + revision(build);
            state_ = State::Ready;
            pendingNotice_ = !dialog_->isVisible();
        } else if (type == "current") state_ = State::Current;
        else return false;
    } else return false;
    render();
    schedule();
    if (pendingNotice_) presentNotice();
    return true;
}

void Updates::render() {
    const bool ready = state_ == State::Ready;
    const bool busy = state_ == State::Checking || state_ == State::Downloading;
    const bool installing = state_ == State::Installing;
    QString title, text;
    switch (state_) {
    case State::Idle:
        title = "Vocum " + installed_;
        text = supported_ ? "Check GitHub for a newer version of this AppImage." : manualGuidance();
        if (!connected_ && reader_ >= 0) text = "Starting the update service…";
        break;
    case State::Current:
        title = "You’re up to date";
        text = "Vocum " + installed_ + " is the latest version for this edition.";
        break;
    case State::Checking:
        title = "Checking for updates";
        text = "Contacting GitHub Releases…";
        break;
    case State::Downloading:
        title = "Downloading Vocum";
        text = detail_;
        break;
    case State::Ready:
        title = (preview_ ? "Pre-release " : "Vocum ") + candidate_ + " is ready";
        text = "Version " + installed_ + " is installed. ";
        text += filtering_ ? "Restarting disconnects Vocum Microphone. Choose Later if you’re in a call. Listening will stay off."
                           : "Restart Vocum to finish installing the verified update.";
        break;
    case State::Installing:
        title = "Preparing to restart";
        text = "Rechecking the downloaded AppImage…";
        break;
    case State::Error:
        title = "Update unavailable";
        text = detail_;
        break;
    }
    dialog_->title->setText(title);
    dialog_->detail->setText(text);
    dialog_->installing = installing;
    dialog_->progress->setVisible(state_ == State::Downloading);
    dialog_->preferences->setVisible(supported_);
    dialog_->automatic->setEnabled(!installing);
    dialog_->previews->setEnabled(!installing && !busy);
    dialog_->interval->setEnabled(!installing && dialog_->automatic->isChecked());
    dialog_->resume->setVisible(ready && filtering_);
    dialog_->dismiss->setText(ready ? "Later" : busy ? "Hide" : "Close");
    dialog_->dismiss->setEnabled(!installing);
    dialog_->install->setVisible(ready);
    dialog_->check->setVisible(supported_ && !busy && !ready && !installing);
    dialog_->releases->setVisible(state_ == State::Error || (!supported_ && (connected_ || reader_ < 0)));
    button_->setRelease(installed_, ready ? candidate_ : QString());
    if (dialog_->isVisible()) dialog_->fit();
}

}

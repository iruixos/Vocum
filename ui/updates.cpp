#include "updates.hpp"
#include "update_view.hpp"
#include "autostart.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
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
const char restoreKey[] = "updates/restorePreviewsOnFailure";

QString failure(const QString &code) {
    if (code == "conflict" || code == "downgrade")
        return "The signed versions conflict with another verified build. Your copy is unchanged.";
    if (code == "selection" || code == "channel")
        return "That version is no longer available for this selection. Choose a version again.";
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

QString buildName(const QJsonObject &item) {
    return item["version"].toString() + revision(item["revision"].toInt());
}

bool validTarget(const QJsonObject &item) {
    static const QRegularExpression version(R"(^\d{1,9}\.\d{1,9}\.\d{1,9}(?:-?(?:alpha|beta|rc)\.?\d{1,9})?\z)");
    static const QRegularExpression hash(R"(^[0-9a-f]{64}\z)");
    return version.match(item["version"].toString()).hasMatch() && hash.match(item["id"].toString()).hasMatch()
        && item["revision"].toInt() > 0 && item["revision"].toInt() < 1000000000;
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
    // Malformed settings must not enable network checks or previews.
    dialog_->automatic->setChecked(settings_.value(automaticKey, false).toString() == "true");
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
    connect(dialog_->choose, &QPushButton::clicked, this, [this] { browse(false); });
    connect(dialog_->refresh, &QPushButton::clicked, this, [this] { browse(true); });
    connect(dialog_->versions, &QComboBox::currentIndexChanged, this, [this] {
        dialog_->legacy->setChecked(false);
        if (browsing_) render();
    });
    connect(dialog_->legacy, &QCheckBox::toggled, this, [this] { if (browsing_) render(); });
    connect(dialog_->prepare, &QPushButton::clicked, this, &Updates::prepareVersion);
    connect(dialog_->dismiss, &QPushButton::clicked, this, [this] {
        if (browsing_) endBrowse();
        else dialog_->reject();
    });
    connect(dialog_, &QDialog::finished, this, [this] { if (browsing_) endBrowse(); });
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

bool Updates::preferencesAvailable() const { return supported_ && !dialog_->installing && !browsing_ && !listing_; }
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
        selection_ = {};
        dialog_->resume->setChecked(false);
    }
    render();
    schedule();
}

void Updates::schedule() {
    periodic_.stop();
    if (browsing_ || listing_) return;
    if (resumeStartup_) {
        resumeStartup_ = false;
        if (supported_ && dialog_->automatic->isChecked()) startup_.start(3000);
    }
    const int hours = dialog_->interval->currentData().toInt();
    if (supported_ && dialog_->automatic->isChecked() && !startup_.isActive() && hours &&
        (state_ == State::Idle || state_ == State::Current || state_ == State::Error))
        periodic_.start(hours * 3600000);
}

void Updates::check() {
    if (browsing_ || listing_ || !supported_ ||
        (state_ != State::Idle && state_ != State::Current && state_ != State::Error)) return;
    startup_.stop();
    periodic_.stop();
    selection_ = {};
    downloadingId_.clear();
    state_ = State::Checking;
    digest_.clear();
    render();
    send({{"type", "check"}, {"include_prereleases", dialog_->previews->isChecked()}});
}

void Updates::browse(bool refresh) {
    if (!supported_ || listing_ || browsing_ != refresh || !dialog_->isVisible() ||
        state_ == State::Checking || state_ == State::Downloading || state_ == State::Installing) return;
    if (!browsing_) {
        resumeStartup_ = startup_.isActive();
        dialog_->setVersions({});
    }
    startup_.stop();
    periodic_.stop();
    browsing_ = listing_ = true;
    listWarning_.clear();
    dialog_->resume->setChecked(false);
    render();
    dialog_->dismiss->setFocus();
    send({{"type", "versions"}, {"include_prereleases", preferences().previews}, {"refresh", refresh}});
}

void Updates::endBrowse() {
    browsing_ = false;
    render();
    schedule();
    if (dialog_->isVisible()) dialog_->choose->setFocus();
}

bool Updates::receiveVersions(const QJsonObject &msg) {
    listing_ = false;
    if (!browsing_) return true; // Back or Close while the request was running.
    if (msg["code"].isString()) {
        dialog_->setVersions({});
        const auto code = msg["code"].toString();
        listWarning_ = code == "edition" ?
            "No compatible signed stable build was found. Older bundles require x86-64-v3 and glibc 2.43." :
            failure(code);
        return true;
    }
    if (!msg["items"].isArray() || msg["items"].toArray().size() > 10 || !msg["warning"].isString())
        return false;
    const auto warning = msg["warning"].toString();
    if (warning == "limited") listWarning_ = "GitHub is limiting requests. Some versions may be missing.";
    else if (!warning.isEmpty()) listWarning_ = "The list is incomplete. Only verified builds are shown.";
    QSet<QString> ids;
    QList<UpdateDialog::VersionChoice> choices;
    const auto entries = msg["items"].toArray();
    for (const auto &entry : entries) {
        auto item = entry.toObject();
        const auto date = item.take("published_at").toString();
        const auto id = item["id"].toString();
        if (!validTarget(item) || !item["prerelease"].isBool() || !item["downgrade"].isBool() ||
            !item["latest"].isBool() || !item["legacy_v3"].isBool() || ids.contains(id) ||
            (item["prerelease"].toBool() && (!preferences().previews || item["latest"].toBool())) ||
            (item["legacy_v3"].toBool() && !item["downgrade"].toBool()) || buildName(item) == installed_)
            return false;
        ids.insert(id);
        choices.append({buildName(item), item, date});
    }
    dialog_->setVersions(choices);
    return true;
}

void Updates::prepareVersion() {
    if (!browsing_ || listing_ || !supported_ || !dialog_->isVisible()) return;
    const auto item = dialog_->versions->currentData().toJsonObject();
    if (!validTarget(item) || (item["prerelease"].toBool() && !preferences().previews) ||
        (item["legacy_v3"].toBool() && !dialog_->legacy->isChecked())) return;
    browsing_ = pendingNotice_ = resumeStartup_ = false;
    selection_ = item;
    digest_.clear();
    downloadingId_.clear();
    candidate_ = buildName(item);
    state_ = State::Checking;
    render();
    dialog_->dismiss->setFocus();
    send({{"type", "select"}, {"id", item["id"]}, {"legacy_v3", item["legacy_v3"]},
          {"include_prereleases", preferences().previews}});
}

void Updates::install() {
    if (browsing_ || listing_ || !dialog_->isVisible() || !supported_ ||
        state_ != State::Ready || digest_.isEmpty() || (preview_ && !preferences().previews)) return;
    state_ = State::Installing;
    resume_ = canResume_ && filtering_ && dialog_->resume->isChecked();
    render();
    if (selection_.isEmpty())
        send({{"type", "install"}, {"id", digest_}, {"resume", resume_}});
    else
        send({{"type", "switch"}, {"id", digest_}, {"resume", resume_},
              {"legacy_v3", selection_["legacy_v3"]}, {"include_prereleases", preferences().previews}});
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
    supported_ = pendingNotice_ = browsing_ = listing_ = resumeStartup_ = false;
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
        if (settings_.contains(restoreKey)) {
            if ((result == "restored" || result == "unchanged") && settings_.value(restoreKey).toString() == "true") {
                const QSignalBlocker block(dialog_->previews);
                dialog_->previews->setChecked(true);
                settings_.setValue(previewKey, true);
            }
            settings_.remove(restoreKey);
            settings_.sync();
        }
        if (result == "updated" || result == "restored" || result == "unchanged") showResult(result);
        else if (supported_ && dialog_->automatic->isChecked()) startup_.start(3000);
    } else if (type == "versions" && listing_) {
        if (!receiveVersions(msg)) return false;
    } else if (type == "quit" && state_ == State::Installing && !digest_.isEmpty() && msg["id"] == digest_) {
        notifier_->setEnabled(false); // The supervisor now closes its pipe and waits for our exit.
        // Only a verified and approved restart may change the beta channel.
        // Older stable builds use their own independent profile.
        if (!preview_ && preferences().previews) {
            settings_.setValue(restoreKey, true);
            settings_.setValue(previewKey, false);
            settings_.sync();
        }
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
            const qint64 received = msg["received"].toInteger(-1), total = msg["total"].toInteger();
            if (received < 0 || received > total || total < 20 || total > 512 * 1024 * 1024 ||
                !validTarget(msg) || (!selection_.isEmpty() && (selection_["id"] != msg["id"] ||
                buildName(selection_) != buildName(msg))) ||
                (!downloadingId_.isEmpty() && downloadingId_ != msg["id"].toString())) return false;
            downloadingId_ = msg["id"].toString();
            candidate_ = buildName(msg);
            state_ = State::Downloading;
            dialog_->progress->setValue(int(100 * received / total));
            detail_ = received == total ? "Verifying the downloaded AppImage…" :
                      QString("%1%  ·  %2 of %3 MiB").arg(dialog_->progress->value())
                          .arg(received / 1048576., 0, 'f', 1).arg(total / 1048576., 0, 'f', 1);
        } else if (type == "ready") {
            preview_ = msg["prerelease"].toBool();
            digest_ = msg["id"].toString();
            if (!validTarget(msg) || !msg["prerelease"].isBool() || (preview_ && !preferences().previews) ||
                (!downloadingId_.isEmpty() && downloadingId_ != digest_) ||
                msg["selected"].toBool() != !selection_.isEmpty()) return false;
            if (!selection_.isEmpty()) {
                auto verified = msg;
                verified.remove("type");
                verified.remove("selected");
                verified.remove("can_resume");
                if (selection_ != verified) return false;
            } else if (msg["downgrade"].toBool() || msg["legacy_v3"].toBool()) return false;
            canResume_ = msg["can_resume"].toBool() && !msg["downgrade"].toBool();
            dialog_->resume->setChecked(false);
            candidate_ = buildName(msg);
            state_ = State::Ready;
            pendingNotice_ = !dialog_->isVisible();
        } else if (type == "current" && selection_.isEmpty() && state_ == State::Checking) state_ = State::Current;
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
    const bool download = state_ == State::Downloading;
    const bool downgrade = ready && selection_.value("downgrade").toBool();
    const auto chosen = dialog_->versions->currentData().toJsonObject();
    const bool available = browsing_ && !listing_ && !chosen.isEmpty();
    const bool legacy = available && chosen["legacy_v3"].toBool();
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
        title = selection_.isEmpty() ? "Checking for updates" : "Verifying Vocum " + candidate_;
        text = selection_.isEmpty() ? "Contacting GitHub Releases…" : "Rechecking the selected release on GitHub…";
        break;
    case State::Downloading:
        title = "Downloading Vocum " + candidate_;
        text = detail_;
        break;
    case State::Ready:
        title = (preview_ ? "Pre-release " : "Vocum ") + candidate_ + " is ready";
        text = "Version " + installed_ + " is installed. ";
        text += filtering_ ? "Restarting disconnects Vocum Microphone. Choose Later if you’re in a call. Listening will stay off."
                           : "Restart Vocum to finish installing the verified update.";
        if (!canResume_ && !downgrade) {
            text = "This build may use a different microphone profile. Filtering and Listen stay off after restart.";
            if (filtering_) text += " Choose Later if you’re in a call.";
        }
        if (downgrade) {
            title = "Downgrade to " + candidate_;
            text = "This replaces Vocum " + installed_ + " with an older verified build. ";
            if (selection_["legacy_v3"].toBool()) text += "Future updates will use x86-64-v3. ";
            if (!preview_) text += "Stable uses its own settings. ";
            text += filtering_ ? "Restarting disconnects your microphone. Filtering stays off."
                               : "Review your settings before restarting filtering.";
        }
        if (!preview_ && preferences().previews) text += " Restarting turns off beta checks in this profile.";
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
    QString note;
    if (browsing_) {
        title = "Choose a version";
        text = listing_ ? "Checking signed releases on GitHub…" : "Installed   ·   Vocum " + installed_;
        if (available) {
            if (legacy) note += "Only the v3 bundle is available for this version. Future updates will stay on v3. ";
            if (chosen["downgrade"].toBool()) note += "Older versions may lack fixes or ignore newer settings. ";
            if (chosen["prerelease"].toBool()) note += "This is a pre-release. ";
            else if (preferences().previews) note += "Installing stable turns off beta checks in this profile. ";
            if (!chosen["latest"].toBool() && preferences().automatic) note += "Automatic checks may offer a newer build. ";
            note += "Vocum will verify the download and ask before restarting.";
        } else if (!listing_ && listWarning_.isEmpty()) {
            note = preferences().previews ? "No other compatible signed builds are available."
                                          : "No other compatible stable builds are available.";
        }
        if (!listing_ && !preferences().previews) note += " Go back and turn on “Include pre-releases” to see betas.";
    }
    dialog_->title->setText(title);
    dialog_->detail->setText(text);
    dialog_->installing = installing;
    dialog_->progress->setVisible(download);
    dialog_->preferences->setVisible(supported_ && !browsing_);
    dialog_->automatic->setEnabled(!installing);
    dialog_->previews->setEnabled(!installing && !busy && !listing_ && !browsing_);
    dialog_->interval->setEnabled(!installing && dialog_->automatic->isChecked());
    dialog_->resume->setVisible(!browsing_ && ready && filtering_ && canResume_);
    dialog_->versions->setVisible(available);
    dialog_->pickerNote->setText(note.trimmed());
    dialog_->pickerNote->setVisible(!note.isEmpty());
    dialog_->pickerWarning->setText(listWarning_);
    dialog_->pickerWarning->setVisible(browsing_ && !listing_ && !listWarning_.isEmpty());
    dialog_->legacy->setVisible(legacy);
    dialog_->refresh->setVisible(browsing_ && !listing_);
    dialog_->refresh->setText(available ? "Refresh" : "Retry");
    dialog_->prepare->setVisible(available);
    dialog_->prepare->setEnabled(available && (!legacy || dialog_->legacy->isChecked()));
    dialog_->prepare->setText(chosen["downgrade"].toBool() ? "Prepare downgrade" : "Prepare update");
    dialog_->choose->setVisible(!browsing_ && supported_ && !busy && !installing);
    dialog_->choose->setEnabled(!listing_);
    dialog_->dismiss->setText(browsing_ ? "Back" : ready ? "Later" : busy ? "Hide" : "Close");
    dialog_->dismiss->setEnabled(!installing);
    dialog_->install->setVisible(ready && !browsing_);
    dialog_->install->setEnabled(!listing_);
    dialog_->install->setText(downgrade ? "Restart && downgrade" : "Restart && install");
    dialog_->install->setAccessibleName(downgrade ? "Restart and downgrade" : "Restart and install");
    dialog_->check->setVisible(!browsing_ && supported_ && !busy && !ready && !installing);
    dialog_->check->setEnabled(!listing_);
    dialog_->releases->setVisible(browsing_ ? !listing_ && !available :
        state_ == State::Error || (!supported_ && (connected_ || reader_ < 0)));
    button_->setRelease(installed_, ready ? candidate_ : QString(), download ? dialog_->progress->value() : -1);
    if (dialog_->isVisible()) dialog_->fit();
}

}

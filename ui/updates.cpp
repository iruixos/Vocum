#include "identity.hpp"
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
#include <QMessageBox>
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
    if (code == "cuda") return "The older build failed its NVIDIA check. Your copy is unchanged.";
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

Updates::Updates(QWidget *panel, QSettings &settings, Theme theme, std::function<QDialog *()> openPage,
                 std::function<void(bool)> restart)
    : QObject(panel), panel_(panel), settings_(settings), openPage_(std::move(openPage)), restart_(std::move(restart)),
      button_(new VersionButton(panel)), view_(new UpdateView(panel)),
      installed_(QCoreApplication::applicationVersion()) {
    button_->setTheme(theme);
    panel->installEventFilter(this);
    // Malformed settings must not enable network checks or previews.
    view_->automatic->setChecked(settings_.value(automaticKey, !beta).toString() == "true");
    view_->previews->setChecked(settings_.value(previewKey, false).toString() == "true");
    const auto saved = settings_.value(intervalKey, 6).toString();
    int index = view_->interval->findData(saved.toInt());
    if (index < 0 || saved != QString::number(saved.toInt())) index = view_->interval->findData(6);
    view_->interval->setCurrentIndex(index);
    independent_ = saved_ = choices();
    requestedPreviews_ = saved_.previews;
    view_->installEventFilter(this);
    connect(button_, &QAbstractButton::clicked, this, &Updates::open);
    connect(view_->automatic, &QCheckBox::toggled, this, &Updates::render);
    connect(view_->hold, &QCheckBox::toggled, this, &Updates::render);
    connect(view_->previews, &QCheckBox::toggled, this, [this] {
        // Never let an automatic request use an unsaved opt-in. Manual
        // checks and the version picker may use the channel on screen.
        if (choices().previews != saved_.previews) {
            resumeStartup_ = startup_.isActive();
            startup_.stop();
        }
        view_->resume->setChecked(false);
        render();
        schedule();
    });
    connect(view_->check, &QPushButton::clicked, this, &Updates::check);
    connect(view_->choose, &QPushButton::clicked, this, [this] { browse(false); });
    connect(view_->refresh, &QPushButton::clicked, this, [this] { browse(true); });
    connect(view_->versions, &QComboBox::currentIndexChanged, this, [this] {
        view_->legacy->setChecked(false);
        if (browsing_) render();
    });
    connect(view_->legacy, &QCheckBox::toggled, this, [this] { if (browsing_) render(); });
    connect(view_->prepare, &QPushButton::clicked, this, &Updates::prepareVersion);
    connect(view_->back, &QPushButton::clicked, this, &Updates::endBrowse);
    connect(view_->later, &QPushButton::clicked, this, [this] {
        deferred_ = !deferred_;
        view_->resume->setChecked(false);
        render();
    });
    connect(view_->install, &QPushButton::clicked, this, &Updates::install);
    connect(view_->releases, &QPushButton::clicked, this, [this] {
        if (!QDesktopServices::openUrl(QUrl("https://github.com/iruixos/Vocum/releases")))
            view_->detail->setText("Open https://github.com/iruixos/Vocum/releases in your browser.");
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
    if (browsing_ && !listing_) view_->refreshIcons();
    view_->update();
}

UpdatePreferences Updates::choices() const {
    return {view_->automatic->isChecked(), view_->previews->isChecked(), view_->interval->currentData().toInt()};
}

// Keep one page with the controller so a download, offer and progress survive
// closing Settings. Return ownership before the transient dialog is deleted.
QWidget *Updates::edit(QDialog *owner, std::function<bool()> hasOtherEdits) {
    editor_ = owner;
    pendingNotice_ = false;
    hasOtherEdits_ = std::move(hasOtherEdits);
    view_->setParent(owner);
    connect(owner, &QDialog::finished, this, [this](int result) { finishEditing(result == QDialog::Accepted); });
    view_->show();
    return view_;
}

void Updates::resetPreferences() {
    if (!supported_ || installing()) return;
    if (browsing_) endBrowse();
    view_->automatic->setChecked(false);
    if (!verity.isEmpty()) view_->hold->setChecked(false);
    view_->interval->setCurrentIndex(view_->interval->findData(6));
    if (view_->previews->isEnabled()) view_->previews->setChecked(false);
}

void Updates::finishEditing(bool accepted) {
    view_->hide();
    view_->setParent(panel_);
    editor_.clear();
    hasOtherEdits_ = {};
    deferred_ = false;
    view_->resume->setChecked(false);
    const bool changed = choices() != saved_ || view_->hold->isChecked() != verity.value("held").toBool()
                         || view_->pause->currentIndex() > 0;
    const bool reschedule = browsing_ || changed;
    browsing_ = false;
    if (changed && accepted && verity.contains("generation")) {
        const auto next = choices();
        QJsonObject options{{"automatic", next.automatic}, {"include_prereleases", next.previews},
                            {"interval", next.interval}};
        send({{"type", "sync_preferences"}, {"generation", verity.value("generation")},
              {"pause", view_->pause->currentData().toString()}, {"held", view_->hold->isChecked()}, {"preferences", options}});
    } else if (changed && accepted && verity.isEmpty()) {
        independent_ = saved_ = choices();
        settings_.setValue(automaticKey, saved_.automatic);
        settings_.setValue(intervalKey, saved_.interval);
        settings_.setValue(previewKey, saved_.previews);
        if (!saved_.automatic) startup_.stop();
    } else if (changed) {
        const QSignalBlocker a(view_->automatic), b(view_->previews);
        view_->hold->setChecked(verity.value("held").toBool());
        view_->updatePause(verity);
        view_->automatic->setChecked(saved_.automatic);
        view_->previews->setChecked(saved_.previews);
        view_->interval->setCurrentIndex(view_->interval->findData(saved_.interval));
    }
    discardMismatchedOffer();
    render();
    if (reschedule) schedule();
}

Updates::State Updates::visibleState() const {
    // Toggling the channel conceals an old offer. Cancel can restore it if
    // the user has not started a new check. Still drain in-flight messages.
    if (requestedPreviews_ != choices().previews && supported_ &&
        (state_ == State::Ready || state_ == State::Current || state_ == State::Error)) return State::Idle;
    return state_;
}

void Updates::discardMismatchedOffer() {
    if (visibleState() == state_) return;
    state_ = State::Idle;
    pendingNotice_ = false;
    digest_.clear();
    selection_ = {};
    view_->resume->setChecked(false);
}

void Updates::setSession(bool active, bool starting) {
    // Opening Settings by hand takes over from unattended microphone
    // discovery. An automatic notice must let the requested start finish.
    if (starting_ && !starting && (pendingNotice_ || !pendingResult_.isEmpty())) notice_.start(0);
    starting_ = starting;
    if (active == filtering_) return;
    filtering_ = active;
    if (!active) {
        resume_ = false;
        view_->resume->setChecked(false);
    }
    if (state_ == State::Ready) render();
}

bool Updates::eventFilter(QObject *obj, QEvent *event) {
    if (obj == view_ && event->type() == QEvent::Show) {
        pendingNotice_ = false;
        if (deferred_) {
            deferred_ = false;
            render();
        }
    }
    if (obj == panel_) {
        switch (event->type()) {
        case QEvent::Show:
        case QEvent::WindowStateChange:
            button_->syncMotion();
            if (pendingNotice_ || !pendingResult_.isEmpty()) notice_.start(0);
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
    if (auto *owner = openPage_()) present(owner);
}

void Updates::presentNotice() {
    if (starting_ || (!pendingNotice_ && pendingResult_.isEmpty()) || panel_->isMinimized() ||
        !panel_->isVisible()) return;
    if (auto *modal = QApplication::activeModalWidget()) {
        // Leave an active settings draft or child modal alone.
        if (view_->isVisible() && modal == editor_) present(editor_);
        else notice_.start(500);
        return;
    }
    open();
}

void Updates::present(QDialog *owner) {
    pendingNotice_ = false;
    if (pendingResult_.isEmpty()) return;
    result_ = updateResult(owner, installed_, pendingResult_);
    pendingResult_.clear();
    connect(result_, &QDialog::finished, this, [this] { result_.clear(); });
    result_->show();
}

void Updates::schedule() {
    periodic_.stop();
    if (!verity.isEmpty() || browsing_ || listing_ || choices().previews != saved_.previews) return;
    if (resumeStartup_) {
        resumeStartup_ = false;
        if (supported_ && saved_.automatic) startup_.start(3000);
    }
    const int hours = saved_.interval;
    if (supported_ && saved_.automatic && !startup_.isActive() && hours &&
        (state_ == State::Idle || state_ == State::Current || state_ == State::Error))
        periodic_.start(hours * 3600000);
}

void Updates::check() {
    const auto state = visibleState();
    if (verity.value("held").toBool() || verity.value("error").toBool()) return;
    if (browsing_ || listing_ || !supported_ ||
        (state != State::Idle && state != State::Current && state != State::Error)) return;
    requestedPreviews_ = choices().previews;
    resumeStartup_ = pendingNotice_ = false;
    startup_.stop();
    periodic_.stop();
    selection_ = {};
    downloadingId_.clear();
    state_ = State::Checking;
    digest_.clear();
    render();
    send({{"type", "check"}, {"include_prereleases", requestedPreviews_}});
}

void Updates::browse(bool refresh) {
    if (!supported_ || listing_ || browsing_ != refresh || !view_->isVisible() ||
        state_ == State::Checking || state_ == State::Downloading || state_ == State::Installing) return;
    if (!browsing_) {
        resumeStartup_ = resumeStartup_ || startup_.isActive();
        view_->setVersions({});
    }
    startup_.stop();
    periodic_.stop();
    browsing_ = listing_ = true;
    listWarning_.clear();
    view_->resume->setChecked(false);
    render();
    view_->back->setFocus();
    send({{"type", "versions"}, {"include_prereleases", choices().previews}, {"refresh", refresh}});
}

void Updates::endBrowse() {
    browsing_ = false;
    render();
    schedule();
    if (view_->isVisible()) view_->choose->setFocus();
}

bool Updates::receiveVersions(const QJsonObject &msg) {
    listing_ = false;
    if (!browsing_) return true; // Back or Close while the request was running.
    if (msg["code"].isString()) {
        view_->setVersions({});
        const auto code = msg["code"].toString();
        listWarning_ = code == "edition" ?
            "No compatible signed stable build was found. Older bundles require NVIDIA, x86-64-v3 and glibc 2.43." :
            failure(code);
        return true;
    }
    if (!msg["items"].isArray() || msg["items"].toArray().size() > 10 || !msg["warning"].isString())
        return false;
    const auto warning = msg["warning"].toString();
    if (warning == "limited") listWarning_ = "GitHub is limiting requests. Some versions may be missing.";
    else if (warning == "hardware") listWarning_ = "No matching older edition. Early bundles need x86-64-v3 and glibc 2.43.";
    else if (warning == "cuda") listWarning_ = "Older builds that require a compatible NVIDIA GPU are hidden.";
    else if (warning == "history") listWarning_ = "Couldn’t check older releases. The list may be incomplete.";
    else if (!warning.isEmpty()) listWarning_ = "The list is incomplete. Only verified builds are shown.";
    QSet<QString> ids;
    QList<UpdateView::VersionChoice> versions;
    const auto entries = msg["items"].toArray();
    for (const auto &entry : entries) {
        auto item = entry.toObject();
        const auto date = item.take("published_at").toString();
        const auto id = item["id"].toString();
        if (!validTarget(item) || !item["prerelease"].isBool() || !item["downgrade"].isBool() ||
            !item["latest"].isBool() || !item["legacy_v3"].isBool() || ids.contains(id) ||
            (item["prerelease"].toBool() && (!choices().previews || item["latest"].toBool())) ||
            (item["legacy_v3"].toBool() && !item["downgrade"].toBool()) || buildName(item) == installed_)
            return false;
        ids.insert(id);
        versions.append({buildName(item), item, date});
    }
    view_->setVersions(versions);
    return true;
}

void Updates::prepareVersion() {
    if (!browsing_ || listing_ || !supported_ || !view_->isVisible()) return;
    const auto item = view_->versions->currentData().toJsonObject();
    if (!validTarget(item) || (item["prerelease"].toBool() && !choices().previews) ||
        (item["legacy_v3"].toBool() && !view_->legacy->isChecked())) return;
    browsing_ = pendingNotice_ = resumeStartup_ = false;
    requestedPreviews_ = choices().previews;
    selection_ = item;
    digest_.clear();
    downloadingId_.clear();
    candidate_ = buildName(item);
    state_ = State::Checking;
    render();
    view_->automatic->setFocus();
    send({{"type", "select"}, {"id", item["id"]}, {"legacy_v3", item["legacy_v3"]},
          {"include_prereleases", choices().previews}});
}

void Updates::install() {
    if (!editor_ || browsing_ || listing_ || deferred_ || !view_->isVisible() || !supported_ ||
        visibleState() != State::Ready || digest_.isEmpty() || (preview_ && !choices().previews)) return;
    if (choices() != saved_ || view_->pause->currentIndex() > 0 || view_->hold->isChecked() != verity.value("held").toBool() || hasOtherEdits_()) {
        QMessageBox confirm(QMessageBox::Question, "Unsaved settings",
                            "Restart without saving your changes?", QMessageBox::Cancel, editor_);
        confirm.setInformativeText("To keep your changes, cancel the restart and choose Save settings first.");
        auto *discard = confirm.addButton("Discard changes and restart", QMessageBox::DestructiveRole);
        confirm.setDefaultButton(QMessageBox::Cancel);
        confirm.exec();
        if (confirm.clickedButton() != discard || !editor_ || !view_->isVisible() ||
            !supported_ || visibleState() != State::Ready) return;
    }
    state_ = State::Installing;
    resume_ = canResume_ && filtering_ && view_->resume->isChecked();
    render();
    if (selection_.isEmpty())
        send({{"type", "install"}, {"id", digest_}, {"resume", resume_}});
    else
        send({{"type", "switch"}, {"id", digest_}, {"resume", resume_},
              {"legacy_v3", selection_["legacy_v3"]}, {"include_prereleases", choices().previews}});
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
    QJsonObject request = message;
    if (verity.contains("generation") && message["type"] != "sync_preferences" && message["type"] != "started")
        request["verity_generation"] = verity.value("generation");
    const auto data = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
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
void Updates::applySync(const QJsonObject &message) {
    startup_.stop();
    periodic_.stop();
    resumeStartup_ = false;
    verity = message.value("verity").toObject();
    saved_ = independent_;
    if (verity.contains("generation")) {
        const auto pref = verity.value("preferences").toObject();
        saved_ = {pref["automatic"].toBool(), pref["include_prereleases"].toBool(), pref["interval"].toInt(6)};
    }
    const QSignalBlocker a(view_->automatic), b(view_->previews), c(view_->hold);
    view_->automatic->setChecked(saved_.automatic);
    view_->interval->setCurrentIndex(view_->interval->findData(saved_.interval));
    view_->previews->setChecked(saved_.previews);
    view_->hold->setChecked(verity.value("held").toBool());
    view_->hold->setVisible(verity.contains("generation"));
    view_->updatePause(verity);
    view_->automatic->setText(verity.contains("generation") ? "Check at Verity startup" : "Check and download at startup");
    view_->automatic->setToolTip(verity.contains("generation") ? "Verity handles scheduled checks." :
                                "Download verified updates automatically. You choose when Vocum restarts.");
    requestedPreviews_ = saved_.previews;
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
                const QSignalBlocker block(view_->previews);
                saved_.previews = requestedPreviews_ = true;
                view_->previews->setChecked(true);
                settings_.setValue(previewKey, true);
            }
            settings_.remove(restoreKey);
            settings_.sync();
        }
        independent_ = saved_;
        if (!msg.value("verity").toObject().isEmpty()) applySync(msg);
        if (result == "updated" || result == "restored" || result == "unchanged") {
            pendingResult_ = result;
            if (panel_->isHidden() || panel_->isMinimized()) panel_->showNormal();
        } else if (supported_ && saved_.automatic && verity.isEmpty()) startup_.start(3000);
    } else if (type == "coordination") {
        browsing_ = listing_ = deferred_ = pendingNotice_ = false;
        selection_ = {};
        digest_.clear();
        candidate_.clear();
        downloadingId_.clear();
        view_->resume->setChecked(false);
        applySync(msg);
        state_ = State::Current;
        detail_ = msg["saved"].toBool() ? "Shared choices saved." :
            "Update settings changed. Review the current choices before trying again.";
        schedule();
    } else if (type == "versions" && listing_) {
        if (!receiveVersions(msg)) return false;
    } else if (type == "quit" && state_ == State::Installing && !digest_.isEmpty() && msg["id"] == digest_) {
        notifier_->setEnabled(false); // The supervisor now closes its pipe and waits for our exit.
        // Only a verified and approved restart may change the beta channel.
        // Older stable builds use their own independent profile.
        if (verity.isEmpty() && beta && !preview_ && saved_.previews) {
            settings_.setValue(restoreKey, true);
            settings_.setValue(previewKey, false);
            settings_.sync();
        }
        restart_(resume_ && filtering_);
        return true;
    } else if (type == "error" && (state_ == State::Checking || state_ == State::Downloading || state_ == State::Installing)) {
        state_ = State::Error;
        detail_ = failure(msg["code"].toString());
        if (msg["code"] == "edition" && !requestedPreviews_)
            detail_ = "The latest stable release has no build for this edition. Enable Include pre-releases to check for betas.";
        view_->resume->setChecked(false);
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
            view_->progress->setValue(int(100 * received / total));
            detail_ = received == total ? "Verifying the downloaded AppImage…" :
                      QString("%1%  ·  %2 of %3 MiB").arg(view_->progress->value())
                          .arg(received / 1048576., 0, 'f', 1).arg(total / 1048576., 0, 'f', 1);
        } else if (type == "ready") {
            preview_ = msg["prerelease"].toBool();
            digest_ = msg["id"].toString();
            if (!validTarget(msg) || !msg["prerelease"].isBool() || (preview_ && !requestedPreviews_) ||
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
            view_->resume->setChecked(false);
            candidate_ = buildName(msg);
            state_ = State::Ready;
            deferred_ = false;
            // Never interrupt or immediately reopen an existing Settings
            // session. The panel footer still signals a verified update.
            pendingNotice_ = !editor_;
        } else if (type == "current" && selection_.isEmpty() && state_ == State::Checking) state_ = State::Current;
        else return false;
    } else return false;
    // A cancelled channel edit can race with a manual check. Validate the
    // reply against the request, then drop it if the channel has changed.
    if (type != "versions") discardMismatchedOffer();
    render();
    schedule();
    if (pendingNotice_ || !pendingResult_.isEmpty()) presentNotice();
    return true;
}

void Updates::render() {
    const auto state = visibleState();
    const bool ready = state == State::Ready;
    const bool busy = state_ == State::Checking || state_ == State::Downloading;
    const bool installing = state_ == State::Installing;
    const bool download = state_ == State::Downloading;
    const bool downgrade = ready && selection_.value("downgrade").toBool();
    const auto chosen = view_->versions->currentData().toJsonObject();
    const bool available = browsing_ && !listing_ && !chosen.isEmpty();
    const bool legacy = available && chosen["legacy_v3"].toBool();
    QString title, text;
    switch (state) {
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
            if (beta && !preview_) text += "Stable uses its own settings. ";
            text += filtering_ ? "Restarting disconnects your microphone. Filtering stays off."
                               : "Review your settings before restarting filtering.";
        }
        if (beta && !preview_ && saved_.previews) text += " Restarting turns off beta checks in this profile.";
        if (deferred_) {
            title = "Restart postponed";
            text = "You’re still using Vocum " + installed_ + ". Review version " + candidate_ +
                   " when you’re ready to restart.";
        }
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
            if (legacy) note += "Future updates will use the v3 edition. ";
            if (chosen["version"].toString().startsWith("1.2."))
                note += "This version requires NVIDIA. ";
            if (chosen["downgrade"].toBool()) note += "Older versions may lack fixes or ignore newer settings. ";
            if (chosen["prerelease"].toBool()) note += "This is a pre-release. ";
            else if (beta && choices().previews) note += "Installing stable turns off beta checks in this profile. ";
            if (!chosen["latest"].toBool() && choices().automatic)
                note += verity.contains("generation") ? "Verity will hold this version. " : "Automatic checks may offer a newer build. ";
            note += "Vocum will verify the download and ask before restarting.";
        } else if (!listing_ && listWarning_.isEmpty()) {
            note = choices().previews ? "No other compatible signed builds are available."
                                      : "No other compatible stable builds are available.";
        }
        if (!listing_ && !choices().previews) note += " Go back and turn on “Include pre-releases” to see betas.";
    }
    const bool linked = verity.contains("generation");
    const bool syncError = verity.value("error").toBool();
    if (syncError) text = "Verity settings are unavailable. Check their permissions and reopen Vocum.";
    else if (linked && !browsing_ && !busy && !installing)
        text += choices().previews != saved_.previews ? " Save settings before checking the new channel." :
            " Synced with Verity. Verity runs scheduled checks.";
    view_->title->setText(title);
    view_->detail->setText(text);
    if (editor_) editor_->setEnabled(!installing);
    view_->progress->setVisible(download);
    view_->preferences->setVisible(supported_ && !browsing_);
    view_->preferences->setEnabled(!syncError);
    view_->hold->setEnabled(!installing && !busy);
    view_->pause->setEnabled(!installing && !busy);
    view_->automatic->setEnabled(!installing);
    view_->previews->setEnabled(!installing && !busy && !listing_ && !browsing_);
    view_->interval->setEnabled(!installing && view_->automatic->isChecked());
    view_->resume->setVisible(!browsing_ && ready && !deferred_ && filtering_ && canResume_);
    view_->versions->setVisible(available);
    view_->pickerNote->setText(note.trimmed());
    view_->pickerNote->setVisible(!note.isEmpty());
    view_->pickerWarning->setText(listWarning_);
    view_->pickerWarning->setVisible(browsing_ && !listing_ && !listWarning_.isEmpty());
    view_->legacy->setVisible(legacy);
    view_->refresh->setVisible(browsing_ && !listing_);
    view_->refresh->setText(available ? "Refresh" : "Retry");
    view_->prepare->setVisible(available);
    view_->prepare->setEnabled(available && (!legacy || view_->legacy->isChecked()));
    view_->prepare->setText(chosen["downgrade"].toBool() ? "Prepare downgrade" : "Prepare update");
    view_->choose->setVisible(!browsing_ && supported_ && !busy && !installing);
    view_->choose->setEnabled(!listing_);
    view_->back->setVisible(browsing_);
    view_->later->setVisible(ready && !browsing_);
    view_->later->setText(deferred_ ? "Review download" : "Later");
    view_->install->setVisible(ready && !browsing_ && !deferred_);
    view_->install->setEnabled(!listing_);
    view_->install->setText(downgrade ? "Restart && downgrade" : "Restart && install");
    view_->install->setAccessibleName(downgrade ? "Restart and downgrade" : "Restart and install");
    view_->check->setVisible(!browsing_ && supported_ && !busy && !ready && !installing);
    const bool dirty = linked && (choices().previews != saved_.previews ||
                                         view_->hold->isChecked() != verity.value("held").toBool());
    view_->check->setEnabled(!listing_ && !dirty && !syncError && !verity.value("held").toBool());
    view_->choose->setEnabled(!listing_ && !dirty && !syncError);
    view_->releases->setVisible(browsing_ ? !listing_ && !available :
        state == State::Error || (!supported_ && (connected_ || reader_ < 0)));
    button_->setRelease(installed_, ready ? candidate_ : QString(), download ? view_->progress->value() : -1);
}

}

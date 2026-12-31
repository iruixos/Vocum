#include "identity.hpp"
#include "autostart.hpp"
#include "aero.hpp"
#include "panel.hpp"
#include "preferences.hpp"
#include "service/voice_options.hpp"
#include "instance.hpp"
#include "theme.hpp"
#include "updates.hpp"
#include "wayland_icons.hpp"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHash>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScopedValueRollback>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSlider>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace {

#ifndef VOCUM_ENGINE_RELATIVE_PATH
#define VOCUM_ENGINE_RELATIVE_PATH "../lib/vocum/vocum-engine"
#endif

QString enginePath() {
    const auto adjacent = QCoreApplication::applicationDirPath() + "/vocum-engine";
    if (QFileInfo(adjacent).isExecutable()) return adjacent;
    return QDir::cleanPath(
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral(VOCUM_ENGINE_RELATIVE_PATH)));
}

QString errorDetail(const QByteArray &log, const QString &fallback) {
    const QString detail = QString::fromUtf8(log.right(1200)).trimmed();
    return detail.isEmpty() ? fallback : detail;
}

enum class Mode { Idle, Starting, Running, Stopping };
enum class FollowUp { None, FilterAndListen, PreviewFiltered };

class VocumWindow : public QWidget {
  public:
    explicit VocumWindow(const QIcon &icon, bool loginFilter = false,
                         bool (*trayAvailable)() = QSystemTrayIcon::isSystemTrayAvailable)
        : defaultIcon_(icon), trayAvailable_(trayAvailable), loginPending_(loginFilter) {
        look_.theme = vocum::themeFromSlug(settings_.value("theme").toString());
        look_.spectrum = vocum::spectrumAccent(settings_.value("spectrumAccent").toString()).name;
        const auto highlight = vocum::parseHighlight(settings_.value("developerHighlight").toString());
        if (highlight.isValid()) look_.highlight = highlight;
        look_.dock = settings_.value("layout").toString() == "dock";
        look_.compact = settings_.value("dockCompact").toString() == "true";
        look_.continuous = settings_.value("meters").toString() == "continuous";
        look_.reduceMotion = settings_.value("reduceMotion").toString() == "true";
        closeToTray_ = settings_.value("minimiseToTray").toString() == "true";
        const auto stored = QJsonDocument::fromJson(settings_.value("voiceProcessing").toByteArray());
        voice_ = vocum::parseVoice(stored.object()).value_or(vocum::VoiceSettings{});
        vocum::applyTheme(look_);
        vocum::prepareAero(*this);
        setObjectName("vocumWindow");
        setWindowTitle(vocum::appTitle());
        const auto themedIcon = vocum::trayIcon(look_.theme, defaultIcon_);
        QApplication::setWindowIcon(themedIcon);
        setWindowIcon(themedIcon);

        auto *shell = new QVBoxLayout(this);
        shell->setContentsMargins(0, 0, 0, 0);
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        panel_ = new vocum::Panel;
        scroll->setWidget(panel_);
        // QScrollArea enables background filling in setWidget. The panel
        // paints its own backdrop, including the alpha channel in Aero.
        panel_->setAutoFillBackground(false);
        scroll->viewport()->setAutoFillBackground(false);
        scroll->setAutoFillBackground(false);
        shell->addWidget(scroll);
        // Migrate only this channel's retired selection. Never overwrite
        // an explicit Temporal choice or the user's pinned GPU.
        auto choice = settings_.value("model", "cadence").toString();
        if (choice == "classic") {
            choice = "cadence";
            settings_.setValue("model", choice);
        }
        panel_->model->setCurrentIndex(std::max(0, panel_->model->findData(choice)));
        bool validStrength = false;
        const int strength = settings_.value("strength").toString().toInt(&validStrength);
        panel_->strength->setValue(validStrength && strength >= 0 && strength <= 100 ? strength : 85);
        panel_->echo->setChecked(settings_.value("cancelEcho").toString() == "true");
        updates_ = new vocum::Updates(this, settings_, look_.theme, [this] { return openSettings(true); },
                                      [this](bool resume) { quitForUpdate(resume); });
        updates_->button()->setParent(panel_);
        panel_->setAppearance(look_, updates_->button());

        connect(panel_->settings, &QPushButton::clicked, this, [this] { openSettings(); });
        connect(panel_->collapse, &QPushButton::clicked, this, [this] {
            if (!look_.dock) return;
            if (!look_.compact) expandedHeight_ = height();
            look_.compact = !look_.compact;
            settings_.setValue("dockCompact", look_.compact);
            panel_->setAppearance(look_, updates_->button());
            fitLayout(true);
            panel_->collapse->setFocus(Qt::OtherFocusReason);
        });
        connect(panel_->input, &QComboBox::activated, this, [this] { selectInput(); });
        connect(panel_->refresh, &QPushButton::clicked, this, [this] {
            cancelLoginStart();
            discover();
        });
        connect(panel_->start, &QPushButton::clicked, this, [this] {
            cancelLoginStart();
            if (mode_ == Mode::Idle)
                startFilter();
            else if (listenOnly_ && mode_ == Mode::Running && !dialog_) {
                followUp_ = FollowUp::FilterAndListen;
                stopFilter();
            }
            else
                stopFilter();
        });
        connect(panel_->model, &QComboBox::currentIndexChanged, this, [this] {
            if (applyingAudio_) return;
            const auto model = panel_->model->currentData().toString();
            settings_.setValue("model", model);
            if (mode_ == Mode::Running && !inputOnly_) {
                command({{"model", model}});
                renderState();
            }
        });
        connect(panel_->echo, &QCheckBox::toggled, this, [this](bool enabled) {
            if (applyingAudio_) return;
            settings_.setValue("cancelEcho", enabled);
            if (mode_ == Mode::Running) command({{"echo", enabled}});
            updateEchoState();
        });
        connect(panel_->strength, &QSlider::valueChanged, this, [this](int value) {
            if (applyingAudio_) return;
            settings_.setValue("strength", value);
            if (mode_ == Mode::Running) command({{"strength", value}});
        });
        connect(panel_->monitor, &QCheckBox::clicked, this, [this](bool enabled) {
            cancelLoginStart();
            if (mode_ == Mode::Idle && enabled)
                startFilter(true, true);
            else if (listenOnly_ && !enabled)
                stopFilter();
            else
                requestMonitor(enabled, false);
        });
        connect(panel_->hideButton, &QPushButton::clicked, this, [this] {
            if (hasTray())
                hide();
            else
                syncTray();
        });
        connect(panel_->mute, &QPushButton::clicked, this, [this] { toggleMute(); });
        bindMute(this);
        muteTimer_.setSingleShot(true);
        connect(&muteTimer_, &QTimer::timeout, this, [this] {
            failSession("Could not confirm mute. Filtering stopped for privacy.");
        });
        configureProcesses();
        syncTray();
        // A tray host can appear after login or vanish during a desktop restart.
        trayCheck_.setObjectName("checkTray");
        trayCheck_.setParent(this);
        connect(&trayCheck_, &QTimer::timeout, this, [this] { syncTray(); });
        trayCheck_.start(3000);
        loginRetry_.setObjectName("loginRetry");
        loginRetry_.setParent(this);
        loginRetry_.setSingleShot(true);
        connect(&loginRetry_, &QTimer::timeout, this, [this] { discover(); });
        if (loginPending_) loginWait_.start();
        discover();
        fitLayout();
    }

    bool hasTray() const { return tray_ && tray_->isVisible() && trayAvailable_(); }

    ~VocumWindow() override {
        // The helper also tears down its PipeWire objects when stdin closes.
        disconnect(&search_, nullptr, this, nullptr);
        disconnect(&gpuSearch_, nullptr, this, nullptr);
        if (gpuSearch_.state() != QProcess::NotRunning) {
            gpuSearch_.kill();
            gpuSearch_.waitForFinished(500);
        }
        disconnect(&worker_, nullptr, this, nullptr);
        if (search_.state() != QProcess::NotRunning) {
            search_.kill();
            search_.waitForFinished(500);
        }
        if (worker_.state() != QProcess::NotRunning) {
            command({{"stop", true}});
            worker_.closeWriteChannel();
            if (!worker_.waitForFinished(600)) {
                worker_.terminate();
                if (!worker_.waitForFinished(500)) {
                    worker_.kill();
                    worker_.waitForFinished(500);
                }
            }
        }
    }

  protected:
    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        layoutSize_ = configuredSize_ = size();
        previousLayoutSize_ = {};
        displacedSize_ = {};
    }

    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        // KWin may replay the last native size or the layout we just left
        // during a focus change. A different drag or tile cancels a replay.
        displacedSize_ = {};
        if (event->spontaneous() && QGuiApplication::platformName() == "wayland") {
            if (size() == configuredSize_ || size() == previousLayoutSize_ ||
                (previousLayoutSize_.isValid() && size() == previousLayoutSize_.expandedTo(minimumSize()))) {
                // Qt 6.8 can report the previous native geometry as oldSize
                // after a minimum height change. Keep the last actual layout.
                displacedSize_ = layoutSize_;
                displacement_.start();
                if (dialog_ || recent(activation_)) restoreOnFocus();
            } else
                previousLayoutSize_ = {};
            configuredSize_ = size();
        }
        if (!displacedSize_.isValid()) layoutSize_ = size();
        // Reflow first. Adjust only a strip or an undersized route after Qt
        // finishes this resize, without overriding a taller user window.
        const bool reflow = panel_->fitWidth(width());
        const bool wrap = !lastMessage_.isEmpty() && width() != event->oldSize().width();
        if (look_.dock && !displacedSize_.isValid() && (reflow || wrap)) {
            QTimer::singleShot(0, this, [this] {
                if (look_.dock && !displacedSize_.isValid() && windowState() == Qt::WindowNoState &&
                    (look_.compact || height() < panel_->preferredSize(width()).height()))
                    fitLayout(true);
            });
        }
    }

    void changeEvent(QEvent *event) override {
        QWidget::changeEvent(event);
        if (event->type() != QEvent::ActivationChange || QGuiApplication::platformName() != "wayland") return;
        activation_.start();
        if (recent(displacement_)) restoreOnFocus();
    }

    void closeEvent(QCloseEvent *event) override {
        if (updateExit_ || quitAfterStop_) return event->ignore();
        if (dialog_) dialog_->reject();
        // Never strand a running microphone in an unreachable window. An
        // explicit Quit or a verified updater restart bypasses this option.
        if (closeToTray_ && hasTray() && !qApp->isSavingSession()) {
            event->ignore();
            hide();
            return;
        }
        if (mode_ != Mode::Idle) {
            event->ignore();
            quitApplication();
            return;
        }
        cancelLoginStart();
        event->accept();
    }

  private:
    static bool recent(const QElapsedTimer &event) {
        // Wayland may send activation and the matching configure in either
        // order, in separate dispatches. Bound the correlation, never delay
        // resizing or undo a custom size on some later focus change.
        return event.isValid() && !event.hasExpired(250);
    }

    void restoreOnFocus() {
        QTimer::singleShot(0, this, [this] {
            const auto restore = displacedSize_;
            displacedSize_ = {};
            if (restore.isValid() && isVisible() && windowState() == Qt::WindowNoState) resize(restore);
        });
    }

    void fitLayout(bool keepWidth = false) {
        const auto space = screen()->availableGeometry().size() - QSize(16, 48);
        const int available = keepWidth ? qMin(width(), space.width()) : space.width();
        panel_->fitWidth(available);
        const auto preferred = panel_->preferredSize(available);
        const bool compact = look_.dock && look_.compact;
        const int minWidth = look_.dock ? 400
                                       : panel_->minimumSizeHint().width() +
                                             style()->pixelMetric(QStyle::PM_ScrollBarExtent);
        auto target = preferred;
        if (keepWidth) {
            target.setWidth(width());
            if (!compact) target.setHeight(qMax(preferred.height(), expandedHeight_));
        }
        target = target.boundedTo(space);
        if (isVisible() && target != size()) previousLayoutSize_ = size();
        setMinimumSize(QSize(minWidth, compact ? 82 : look_.dock ? 215 : 350).boundedTo(space));
        resize(target);
    }

    void selectInput() {
        cancelLoginStart();
        settings_.setValue("input", panel_->input->currentData());
        issue_.clear();
        renderState();
    }

    void applyLook(const vocum::Appearance &look) {
        const auto previousTheme = vocum::currentStyle().id;
        const auto previousColour = vocum::currentStyle().selection;
        vocum::applyTheme(look);
        // Sending an icon to Wayland allocates a shared buffer for every
        // size. Reuse it while previewing unrelated settings.
        if (previousTheme != look.theme || previousColour != vocum::currentStyle().selection) {
            const auto icon = vocum::trayIcon(look.theme, defaultIcon_);
            QApplication::setWindowIcon(icon);
            setWindowIcon(icon);
            if (tray_) tray_->setIcon(icon);
        }
        updates_->setTheme(look.theme);
        panel_->setAppearance(look, updates_->button());
    }

    vocum::AudioSettings currentAudio() const {
        return {panel_->model->currentData().toString(), panel_->strength->value(), voice_, panel_->echo->isChecked()};
    }

    void sendAudioChanges(const vocum::AudioSettings &before, const vocum::AudioSettings &value) {
        if (mode_ != Mode::Running || inputOnly_ || checking_) return;
        QJsonObject changed;
        if (before.model != value.model) changed.insert("model", value.model);
        if (before.strength != value.strength) changed.insert("strength", value.strength);
        if (before.echo != value.echo) changed.insert("echo", value.echo);
        if (before.voice != value.voice) changed.insert("voice", vocum::voiceOptions(value.voice));
        if (!changed.isEmpty()) command(changed);
    }

    void applyAudio(const vocum::AudioSettings &value) {
        const auto before = currentAudio();
        if (before == value) return;
        // Keep the panel and live session in sync, but never write a draft
        // into QSettings. Its delayed flush can outlive this dialog.
        const QScopedValueRollback guard(applyingAudio_, true);
        panel_->model->setCurrentIndex(panel_->model->findData(value.model));
        panel_->strength->setValue(value.strength);
        panel_->echo->setChecked(value.echo);
        voice_ = value.voice;
        sendAudioChanges(before, value);
        if (mode_ == Mode::Running && before.model != value.model) renderState();
        updateEchoState();
        syncListening();
    }

    void bindMute(QWidget *owner) {
        auto *shortcut = new QShortcut(QKeySequence("Ctrl+Shift+M"), owner);
        shortcut->setAutoRepeat(false);
        connect(shortcut, &QShortcut::activated, this, [this] { toggleMute(); });
    }

    void toggleMute() {
        if (mode_ != Mode::Running || listenOnly_ || muteTimer_.isActive()) return;
        muteTimer_.start(1500);
        command({{"mute", !muted_}});
        if (!muted_) {
            listeningBeforeSettings_ = false;
            if (panel_->monitor->isChecked() || monitorPending_) requestMonitor(false, false);
        }
        renderState();
    }

    bool canResume() const {
        return !listenOnly_ && mode_ == Mode::Running && !muted_ && !muteTimer_.isActive();
    }

    void requestMonitor(bool enabled, bool raw) {
        if (mode_ != Mode::Running || checking_ || (enabled && (muted_ || muteTimer_.isActive()))) return;
        panel_->monitor->setChecked(enabled);
        QJsonObject request{{"monitor", enabled}};
        if (monitorRaw_ != raw) request.insert("monitorRaw", raw);
        monitorRaw_ = raw;
        monitorPending_ = true;
        monitorMessage_.clear();
        monitorTimer_.start(8000);
        command(request);
        renderState();
    }

    void listenInSettings(bool enabled, bool raw) {
        if (mode_ == Mode::Idle && enabled) {
            cancelLoginStart();
            startFilter(true, raw);
        } else if (listenOnly_ && !enabled) {
            followUp_ = FollowUp::None;
            stopFilter();
        } else if (inputOnly_ && !raw && mode_ == Mode::Running) {
            // A cold raw preview has no CUDA context. Replace that private
            // stream only after its lock and all of its nodes are gone.
            followUp_ = FollowUp::PreviewFiltered;
            stopFilter();
        } else if (mode_ == Mode::Running && !monitorPending_) {
            listeningEdited_ = true;
            requestMonitor(enabled, raw);
        }
        syncListening();
    }

    void syncListening() {
        if (!dialog_) return;
        const bool availableCheck = mode_ == Mode::Idle && !scanning_ && !dialog_->selectedInput().isEmpty();
        dialog_->syncCheck(checking_, availableCheck,
                           !issue_.isEmpty() ? issue_ : availableCheck ? QString{} : mode_ == Mode::Idle ? "Select a microphone first."
                           : "Stop filtering or listening to start a private check. Live timing is shown below.");
        if (checking_ || muted_ || muteTimer_.isActive()) {
            dialog_->syncListen(false, false, false, false, checking_ ? "Finish the mic check before listening."
                                    : "Microphone muted. Press Ctrl+Shift+M in Vocum to unmute.");
            return;
        }
        const bool running = mode_ == Mode::Running;
        const bool listening = listenOnly_ || panel_->monitor->isChecked();
        const bool available = mode_ == Mode::Idle ? !scanning_ && !dialog_->selectedInput().isEmpty()
                               : listenOnly_ ? mode_ != Mode::Stopping
                                             : running && !monitorPending_;
        QString message;
        if (!issue_.isEmpty()) message = issue_;
        else if (!monitorMessage_.isEmpty()) message = monitorMessage_;
        else if (mode_ == Mode::Starting) message = "Opening the microphone…";
        else if (mode_ == Mode::Stopping) message = "Releasing the microphone…";
        else if (monitorPending_) message = "Switching headphone playback…";
        else if (listening && monitorRaw_)
            message = listenOnly_ ? "Raw microphone in headphones only. Choose Filtered to compare."
                                  : "You hear raw input. Your call still receives Vocum’s filtered output.";
        else if (listening) message = listenOnly_ ? "Filtered preview only. Closing settings stops listening."
                                                  : "Your call hears changes live. Echo cancellation pauses while listening.";
        else if (!available) message = scanning_ ? "Looking for microphones…" : "Choose a microphone to listen.";
        else message = running ? "Your call hears changes live. Save to keep them. Listen with headphones."
                               : "Use headphones to preview your voice. Save to keep your changes.";
        const bool canSwitch = mode_ == Mode::Idle || (running && !monitorPending_);
        dialog_->syncListen(listening, available, canSwitch, monitorRaw_, message);
    }

    QDialog *openSettings(bool showUpdates = false) {
        if (updateExit_ || quitAfterStop_) return nullptr;
        if (auto *modal = QApplication::activeModalWidget(); modal && modal != dialog_) {
            modal->raise();
            modal->activateWindow();
            return nullptr;
        }
        if (dialog_) {
            if (showUpdates) dialog_->showUpdates();
            if (dialog_->isMinimized()) dialog_->showNormal();
            dialog_->raise();
            dialog_->activateWindow();
            return dialog_;
        }
        if (loginPending_) {
            // Editing settings takes over from unattended login. A device
            // reconnect must not start capture while previewing a draft.
            cancelLoginStart();
            renderState();
        }
        vocum::Preferences saved;
        saved.look = look_;
        saved.closeToTray = closeToTray_;
        saved.input = panel_->input->currentData().toString();
        saved.gpu = settings_.value("processingGpu").toString();
        saved.lowLatency = settings_.value("lowLatency").toBool();
        saved.audio = currentAudio();
        listeningBeforeSettings_ = panel_->monitor->isChecked();
        rawBeforeSettings_ = monitorRaw_;
        listeningEdited_ = false;
        saved.login = vocum::loginMode();
        dialog_ = new vocum::SettingsDialog(
            this, saved, *updates_,
            [this](vocum::Appearance look) {
                // Preview colours and motion now. Resize on Save.
                look.dock = look_.dock;
                look.compact = look_.compact;
                applyLook(look);
            },
            [this] {
                cancelLoginStart();
                discover();
            },
            [this](const vocum::AudioSettings &value) { applyAudio(value); },
            [this](bool enabled, bool raw) { listenInSettings(enabled, raw); },
            [this] {
                if (gpuSearch_.state() == QProcess::NotRunning) {
                    gpuTimer_.start(8000);
                    gpuSearch_.start(enginePath(), {"--list-gpus"});
                }
            });
        dialog_->checkAction = [this](const QString &action) {
            if (action == "start" && mode_ == Mode::Idle) startFilter(true, false, false, true);
            else if (checking_ && action == "clear") stopFilter();
            else if (checking_ && mode_ == Mode::Running) command({{"replay", action}});
        };
        bindMute(dialog_);
        syncDialog();
        dialog_->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog_, &QDialog::finished, this, [this, saved](int result) {
            auto *closed = dialog_;
            dialog_ = nullptr;
            if (followUp_ == FollowUp::PreviewFiltered) followUp_ = FollowUp::None;
            if (listenOnly_ && !panelPreview_) stopFilter();
            if (result != QDialog::Accepted) {
                applyAudio(saved.audio);
                if (listeningEdited_ && !listenOnly_ && mode_ == Mode::Running &&
                    (panel_->monitor->isChecked() != listeningBeforeSettings_ || monitorRaw_ != rawBeforeSettings_))
                    requestMonitor(listeningBeforeSettings_, rawBeforeSettings_);
                return applyLook(look_);
            }
            saveSettings(saved, closed->choices(), closed->themeChosen());
        });
        if (showUpdates) dialog_->showUpdates();
        dialog_->open();
        return dialog_;
    }

    QString processorName() const {
        if (cpuOnly_) return "CPU";
        if (!gpu_.isEmpty() && panel_->model->currentData() == "cadence") return "CPU + " + gpu_;
        return gpu_;
    }

    void syncDialog() {
        if (dialog_) dialog_->syncSession(*panel_, scanning_, loginChangePending_, hasTray(), processorName());
        if (mode_ != Mode::Running) voiceLevels_ = {};
        if (dialog_) dialog_->setVoiceLevels(voiceLevels_);
        syncListening();
    }

    void saveSettings(const vocum::Preferences &old, const vocum::Preferences &value, bool themeChosen) {
        const bool resizePanel =
            value.look.dock != look_.dock || (look_.dock && value.look.compact != look_.compact);
        look_ = value.look;
        closeToTray_ = value.closeToTray;
        // Preserve future theme IDs until the user explicitly chooses another theme.
        if (themeChosen) settings_.setValue("theme", vocum::themeSlug(look_.theme));
        settings_.setValue("developerHighlight", look_.highlight.name());
        settings_.setValue("spectrumAccent", look_.spectrum);
        settings_.setValue("layout", look_.dock ? "dock" : "orbit");
        settings_.setValue("dockCompact", look_.compact);
        settings_.setValue("meters", look_.continuous ? "continuous" : "segments");
        settings_.setValue("reduceMotion", look_.reduceMotion);
        settings_.setValue("minimiseToTray", closeToTray_);
        applyLook(look_);
        if (resizePanel) fitLayout();
        if (mode_ == Mode::Idle || listenOnly_) {
            if (value.lowLatency != old.lowLatency) settings_.setValue("lowLatency", value.lowLatency);
            if (value.gpu != old.gpu) settings_.setValue("processingGpu", value.gpu);
            const int input = panel_->input->findData(value.input);
            if (!scanning_ && input >= 0 && (value.input != old.input || input != panel_->input->currentIndex())) {
                panel_->input->setCurrentIndex(input);
                selectInput();
            }
        }
        applyAudio(value.audio);
        if (old.audio.model != value.audio.model) settings_.setValue("model", value.audio.model);
        if (old.audio.echo != value.audio.echo) settings_.setValue("cancelEcho", value.audio.echo);
        if (old.audio.strength != value.audio.strength) settings_.setValue("strength", value.audio.strength);
        if (old.audio.voice != value.audio.voice) {
            const auto options = vocum::voiceOptions(value.audio.voice);
            settings_.setValue("voiceProcessing", QJsonDocument(options).toJson(QJsonDocument::Compact));
        }
        if (old.login != value.login && !loginChangePending_ && !scanning_) changeLogin(value.login);
        settings_.sync();
        if (settings_.status() != QSettings::NoError)
            QMessageBox::warning(this, "Settings",
                                 "Vocum could not save these settings. They apply to this session only.");
        renderState();
    }

    void changeLogin(vocum::LoginMode mode) {
        loginChangePending_ = true;
        vocum::requestLoginMode(mode, this, [this, mode](const QString &error) {
            loginChangePending_ = false;
            if (!error.isEmpty())
                QMessageBox::warning(this, "At login", error);
            else {
                cancelLoginStart();
                if (mode == vocum::LoginMode::Filter && panel_->input->currentIndex() >= 0)
                    settings_.setValue("input", panel_->input->currentData());
            }
            renderState();
        });
    }

    void quitApplication() {
        if (updateExit_ || quitAfterStop_) return;
        quitAfterStop_ = true;
        cancelLoginStart();
        if (mode_ == Mode::Idle)
            QCoreApplication::exit(0);
        else
            stopFilter();
    }

    void syncTray() {
        if (updateExit_ || quitAfterStop_) return;
        const bool available = trayAvailable_();
        if (available && !tray_) {
            tray_ = new QSystemTrayIcon(windowIcon(), this);
            auto *menu = new QMenu(this);
            menu->addAction("Open " + vocum::appTitle(), this, [this] { showPanel(); });
            menu->addAction("Settings…", this, [this] {
                showPanel();
                openSettings();
            });
            menu->addAction("Updates…", this, [this] {
                showPanel();
                updates_->open();
            });
            trayMute_ = menu->addAction("Mute microphone", this, [this] { toggleMute(); });
            trayStop_ = menu->addAction("Stop filtering", this, [this] { stopFilter(); });
            menu->addSeparator();
            menu->addAction("Quit " + vocum::appTitle(), this, [this] { quitApplication(); });
            tray_->setContextMenu(menu);
            connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) showPanel();
            });
        }
        if (!tray_ || tray_->isVisible() == available) return;
        tray_->setVisible(available);
        if (!available && !isVisible()) showPanel();
        renderState();
    }

    void showPanel() {
        showNormal();
        raise();
        activateWindow();
    }

    void configureProcesses() {
        // The audio engine normally reports levels every 100 ms. Leave
        // room for first-use CUDA compilation and the graph's own timeouts.
        workerTimer_.setObjectName("audioWatchdog");
        workerTimer_.setParent(this);
        workerTimer_.setSingleShot(true);
        connect(&workerTimer_, &QTimer::timeout, this, [this] {
            if (mode_ == Mode::Starting)
                failSession("The microphone or filter took too long to start. Check your device and try again.");
            else if (mode_ == Mode::Running)
                failSession("The audio helper stopped responding. Check your audio session and restart filtering.");
        });
        monitorTimer_.setObjectName("monitorWatchdog");
        monitorTimer_.setParent(this);
        monitorTimer_.setSingleShot(true);
        connect(&monitorTimer_, &QTimer::timeout, this, [this] {
            // After a lost acknowledgement we cannot tell whether playback
            // is on. Close the whole graph instead of showing a false state.
            if (mode_ == Mode::Running && monitorPending_)
                failSession("Listening could not be confirmed. Filtering stopped. Check your audio output and try again.");
        });
        // A slow or missing driver must not hold up microphone discovery.
        gpuTimer_.setSingleShot(true);
        connect(&gpuTimer_, &QTimer::timeout, this, [this] { gpuSearch_.kill(); });
        connect(&gpuSearch_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                gpuTimer_.stop();
                if (dialog_) dialog_->setGpus({});
            }
        });
        connect(&gpuSearch_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            gpuTimer_.stop();
            const auto data = QJsonDocument::fromJson(gpuSearch_.readAllStandardOutput()).object();
            gpuSearch_.readAllStandardError();
            if (dialog_) dialog_->setGpus(!code && status == QProcess::NormalExit
                                          ? data.value("gpus").toArray() : QJsonArray{});
        });
        searchTimer_.setSingleShot(true);
        connect(&searchTimer_, &QTimer::timeout, this, [this] {
            listTimeout_ = true;
            search_.kill();
        });
        connect(&search_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                searchTimer_.stop();
                issue_ = "Vocum could not start its audio helper. Reinstall the Vocum package.";
                finishDiscovery(false);
            }
        });
        connect(&search_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exitStatus) {
            searchTimer_.stop();
            const auto body = QJsonDocument::fromJson(search_.readAllStandardOutput()).object();
            if (listTimeout_) {
                issue_ = "PipeWire took too long to respond. Check your audio session and refresh.";
            } else if (exitStatus != QProcess::NormalExit || code || !body.value("sources").isArray()) {
                issue_ = body.value("message").toString();
                if (issue_.isEmpty())
                    issue_ = errorDetail(search_.readAllStandardError(),
                                         "Microphones could not be listed. Check that PipeWire and WirePlumber are "
                                         "running, then refresh.");
            } else {
                populateInputs(body.value("sources").toArray(), body.value("default").toString());
            }
            finishDiscovery();
        });
        connect(&worker_, &QProcess::readyReadStandardOutput, this, [this] { readEvents(); });
        connect(&worker_, &QProcess::readyReadStandardError, this,
                [this] { workerLog_ = (workerLog_ + worker_.readAllStandardError()).right(4096); });
        connect(&worker_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                issue_ = "Vocum could not start its audio helper. Reinstall the Vocum package.";
                endSession();
            }
        });
        connect(&worker_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exitStatus) {
            readEvents();
            if (issue_.isEmpty() && mode_ != Mode::Stopping) {
                issue_ = errorDetail(workerLog_ + worker_.readAllStandardError(),
                                     exitStatus == QProcess::NormalExit && !code
                                         ? "Filtering ended. Start again to reconnect."
                                         : "The filter stopped unexpectedly. Check the microphone and try again.");
            }
            endSession();
        });
        stopTimer_.setSingleShot(true);
        connect(&stopTimer_, &QTimer::timeout, this, [this] { worker_.kill(); });
    }

    void populateInputs(const QJsonArray &devices, const QString &systemDefault) {
        QHash<QString, int> names, ids;
        for (const auto device : devices) {
            const auto fields = device.toObject();
            ++ids[fields.value("id").toString()];
            ++names[fields.value("name").toString()];
        }
        for (const auto device : devices) {
            const auto fields = device.toObject();
            const auto id = fields.value("id").toString();
            if (id.trimmed().isEmpty() || id.contains(QChar::Null) || id == "vocum.microphone" || ids[id] != 1)
                continue;
            QString name = fields.value("name").toString();
            if (name.trimmed().isEmpty())
                name = id;
            else if (names[name] > 1)
                name += " · " + id;
            panel_->input->addItem(name, id);
        }
        if (!panel_->input->count()) {
            issue_ = "No input microphones found. Connect or enable a microphone, then refresh.";
            return;
        }
        int index = panel_->input->findData(preferredInput_);
        if (!loginPending_ && preferredInput_.isEmpty())
            index = std::max(panel_->input->findData(systemDefault), 0);
        if (!loginPending_ && index < 0)
            issue_ = "The saved microphone is unavailable. Reconnect it and refresh, or select another input.";
        panel_->input->setCurrentIndex(index);
    }

    void cancelLoginStart() {
        loginPending_ = false;
        loginRetry_.stop();
    }

    void quitForUpdate(bool resume) {
        if (quitAfterStop_ || updateExit_) return;
        // Only the supervisor's final, digest-matched request can reach this
        // path. Never restart the monitor output or change the login mode.
        const bool active = canResume();
        cancelLoginStart();
        if (resume && active) settings_.setValue("input", panel_->input->currentData());
        settings_.sync();
        updateExit_ = resume && active && settings_.status() == QSettings::NoError ? 43 : 42;
        if (tray_) tray_->hide();
        setEnabled(false);
        searchTimer_.stop();
        disconnect(&search_, nullptr, this, nullptr);
        if (search_.state() != QProcess::NotRunning) {
            search_.kill();
            search_.waitForFinished(1000);
        }
        if (mode_ == Mode::Idle)
            QCoreApplication::exit(updateExit_);
        else
            stopFilter(); // endSession exits only once the audio helper has finished.
    }

    void finishDiscovery(bool retryable = true) {
        scanning_ = false;
        if (loginPending_) {
            if (!preferredInput_.isEmpty() && panel_->input->currentData().toString() == preferredInput_) {
                cancelLoginStart();
                startFilter();
                return;
            }
            if (retryable && !preferredInput_.isEmpty() && loginWait_.elapsed() < 20000) {
                issue_.clear();
                loginRetry_.start(1500);
                renderState();
                return;
            }
            cancelLoginStart();
            if (issue_.isEmpty())
                issue_ =
                    preferredInput_.isEmpty()
                        ? "Select a microphone to use for login filtering."
                        : "The saved microphone is unavailable. Reconnect it and refresh, or select another input.";
            showPanel();
        }
        renderState();
    }

    void discover() {
        if (mode_ != Mode::Idle || scanning_) return;
        preferredInput_ = settings_.value("input").toString();
        panel_->input->clear();
        issue_.clear();
        scanning_ = true;
        listTimeout_ = false;
        renderState();
        searchTimer_.start(8000);
        search_.start(enginePath(), {"--list"});
    }

    void startFilter(bool listenOnly = false, bool raw = false, bool listenOnStart = false, bool checking = false) {
        if (scanning_ || mode_ != Mode::Idle || (listenOnly && !raw && !dialog_)) return;
        const bool draft = listenOnly && dialog_;
        const QString source = draft ? dialog_->selectedInput() : panel_->input->currentData().toString();
        if (source.isEmpty() || panel_->input->findData(source) < 0) return;
        listenOnly_ = listenOnly;
        panelPreview_ = listenOnly && !draft;
        inputOnly_ = monitorRaw_ = listenOnly && raw;
        checking_ = checking;
        listenOnStart_ = !checking && (listenOnly || listenOnStart);
        issue_.clear();
        workerLog_.clear();
        gpu_.clear();
        mode_ = Mode::Starting;
        renderState();
        QStringList args{"--input",    source,
                         "--strength", QString::number(panel_->strength->value()),
                         "--model",    panel_->model->currentData().toString()};
        startingAudio_ = currentAudio();
        if (voice_.enabled())
            args << "--voice" << QString::fromUtf8(QJsonDocument(vocum::voiceOptions(voice_)).toJson(QJsonDocument::Compact));
        if (checking_) args.append("--mic-check");
        else if (listenOnly_) args.append("--listen-only");
        else if (panel_->echo->isChecked()) args.append("--echo");
        const auto gpu = draft ? dialog_->selectedGpu() : settings_.value("processingGpu").toString();
        if (inputOnly_) args = {"--input", source, "--listen-input"};
        if (draft ? dialog_->lowLatency() : settings_.value("lowLatency").toBool()) args << "--low-latency";
        if (!inputOnly_ && !gpu.isEmpty()) args << "--gpu" << gpu;
        workerTimer_.start(30000);
        worker_.start(enginePath(), args);
    }

    void command(const QJsonObject &object) {
        if (worker_.state() == QProcess::Running)
            worker_.write(QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
    }

    void stopFilter() {
        if (mode_ == Mode::Stopping || mode_ == Mode::Idle) return;
        workerTimer_.stop();
        muteTimer_.stop();
        monitorTimer_.stop();
        mode_ = Mode::Stopping;
        command({{"stop", true}});
        worker_.closeWriteChannel();
        stopTimer_.start(2000);
        renderState();
    }

    void failSession(const QString &reason) {
        if (mode_ != Mode::Starting && mode_ != Mode::Running) return;
        issue_ = reason;
        if (worker_.state() != QProcess::NotRunning) stopFilter();
    }

    void readEvents() {
        constexpr qint64 maxLine = 16 * 1024;
        while (worker_.canReadLine()) {
            const auto line = worker_.readLine(maxLine + 1);
            if (mode_ == Mode::Stopping) continue;
            if (!line.endsWith('\n')) {
                failSession("The audio helper sent an oversized message. Restart filtering.");
                break;
            }
            const auto evt = QJsonDocument::fromJson(line).object();
            const auto type = evt.value("event").toString();
            if (type.isEmpty()) {
                failSession("The audio helper sent an invalid message. Restart filtering.");
            } else if (type == "error") {
                const auto message = evt.value("message").toString().trimmed();
                failSession(message.isEmpty() ? "The audio helper reported an error." : message.left(1200));
            } else if (type == "ready" && mode_ == Mode::Starting) {
                mode_ = Mode::Running;
                sendAudioChanges(startingAudio_, currentAudio());
                workerTimer_.start(12000);
                gpu_ = evt.value("gpu").toString();
                cpuOnly_ = evt.value("cpuOnly").toBool();
                if (listenOnStart_) requestMonitor(true, inputOnly_);
                if (!listenOnly_) settings_.setValue("input", panel_->input->currentData());
                renderState();
            } else if (type == "mute" && mode_ == Mode::Running && evt.value("muted").isBool()) {
                muted_ = evt.value("muted").toBool();
                muteTimer_.stop();
                if (muted_) panel_->setLevels(0., 0.);
                renderState();
            } else if (type == "check" && mode_ == Mode::Running && checking_) {
                workerTimer_.start(12000);
                if (dialog_) dialog_->checkProgress(evt);
            } else if (type == "monitor" && mode_ == Mode::Running && evt.value("enabled").isBool()) {
                // Closing Settings can reverse an in-flight monitor request.
                // Ignore a stale success until the requested state is confirmed.
                const bool enabled = evt.value("enabled").toBool();
                if (monitorPending_ && enabled != panel_->monitor->isChecked() &&
                    evt.value("message").toString().isEmpty()) continue;
                monitorTimer_.stop();
                monitorPending_ = false;
                panel_->monitor->setChecked(enabled);
                monitorMessage_ = evt.value("message").toString();
                if (listenOnly_ && !enabled) {
                    failSession(monitorMessage_.isEmpty() ? "Could not start listening. Check your audio output."
                                                         : monitorMessage_);
                    continue;
                }
                renderState();
            } else if (type == "levels" && mode_ == Mode::Running &&
                       evt.value("input").isDouble() && evt.value("output").isDouble()) {
                workerTimer_.start(12000);
                const bool playback = evt.value("playback").toBool();
                if (playback != playbackConnected_) {
                    playbackConnected_ = playback;
                    updateEchoState();
                }
                panel_->setLevels(std::clamp(evt.value("input").toDouble(), 0., 1.),
                                  inputOnly_ ? 0. : std::clamp(evt.value("output").toDouble(), 0., 1.));
                voiceLevels_ = evt;
                if (dialog_) dialog_->setVoiceLevels(voiceLevels_);
            }
        }
        if (worker_.bytesAvailable() >= maxLine) {
            worker_.readAllStandardOutput();
            failSession("The audio helper sent an oversized message. Restart filtering.");
        }
    }

    void updateEchoState() {
        if (muted_)
            panel_->setEchoState("Paused while muted");
        else if (mode_ != Mode::Running || !panel_->echo->isChecked())
            panel_->setEchoState("Uses desktop playback");
        else if (panel_->monitor->isChecked())
            panel_->setEchoState("Paused while listening");
        else
            panel_->setEchoState(playbackConnected_ ? "Playback connected" : "Waiting for playback");
    }

    void endSession() {
        const auto followUp = followUp_;
        followUp_ = FollowUp::None;
        muted_ = checking_ = false;
        muteTimer_.stop();
        cpuOnly_ = inputOnly_ = panelPreview_ = monitorRaw_ = listenOnStart_ = false;
        listenOnly_ = listeningBeforeSettings_ = listeningEdited_ = false;
        playbackConnected_ = false;
        workerTimer_.stop();
        monitorTimer_.stop();
        stopTimer_.stop();
        gpu_.clear();
        mode_ = Mode::Idle;
        panel_->monitor->setChecked(false);
        monitorPending_ = false;
        monitorMessage_.clear();
        panel_->setLevels(0., 0.);
        renderState();
        if (updateExit_)
            QCoreApplication::exit(updateExit_);
        else if (quitAfterStop_)
            QCoreApplication::exit(0);
        else if (issue_.isEmpty() && followUp == FollowUp::FilterAndListen)
            startFilter(false, false, true);
        else if (issue_.isEmpty() && followUp == FollowUp::PreviewFiltered && dialog_)
            startFilter(true);
        else if (!isVisible() && !issue_.isEmpty())
            showPanel();
    }

    void renderState() {
        const bool idle = mode_ == Mode::Idle;
        updates_->setSession(canResume(), loginPending_);
        const bool canMute = !listenOnly_ && mode_ == Mode::Running && !muteTimer_.isActive();
        panel_->setMute(muted_, canMute);
        panel_->input->setEnabled(idle && !scanning_ && panel_->input->count() > 0);
        panel_->refresh->setEnabled(idle && !scanning_);
        panel_->model->setEnabled(idle || (mode_ == Mode::Running && !cpuOnly_));
        panel_->echo->setEnabled(idle || mode_ == Mode::Running);
        updateEchoState();
        panel_->strength->setEnabled(idle || mode_ == Mode::Running);
        panel_->monitor->setEnabled(idle ? panel_->input->currentIndex() >= 0 && !scanning_
                                        : mode_ == Mode::Running && !monitorPending_ && !muted_ && !checking_ && !muteTimer_.isActive());
        const bool raw = idle || (monitorRaw_ && panel_->monitor->isChecked());
        panel_->monitor->setAccessibleName(raw ? "Listen to raw microphone" : "Listen to filtered microphone");
        panel_->monitor->setAccessibleDescription(panel_->monitor->isChecked()
                                                  ? (raw && !listenOnly_ ? "Raw input" : "Listening") : "");
        panel_->monitor->setToolTip(raw ? "Listen to the original microphone. Use headphones to avoid feedback."
                                        : "Listen to the filtered microphone. Use headphones to avoid feedback.");
        panel_->start->setEnabled(mode_ != Mode::Stopping &&
                                  (!idle || (panel_->input->currentIndex() >= 0 && !scanning_)));
        QString state, button, info;
        switch (mode_) {
        case Mode::Idle:
            state = scanning_ ? "Scanning" : issue_.isEmpty() ? "Standby" : "Attention";
            button = "Start filtering";
            info = scanning_ ? "Looking for microphones…"
                             : "Start filtering, then select Vocum Microphone in your calling or recording app.";
            if (loginRetry_.isActive()) info = "Waiting for the saved microphone…";
            break;
        case Mode::Starting:
            state = "Starting";
            button = "Cancel";
            info = inputOnly_ ? "Opening the microphone for raw listening…" : "Opening the microphone and starting the filter…";
            break;
        case Mode::Running:
            state = inputOnly_ ? "Raw input" : listenOnly_ ? "Listening" : "Filtering";
            button = panelPreview_ ? "Start filtering" : listenOnly_ ? "Stop listening" : "Stop filtering";
            info = inputOnly_ ? "Raw input in headphones. Vocum Microphone is off."
                 : listenOnly_ ? "Headphone preview only. Vocum Microphone is off."
                 : raw ? "Raw input in headphones. Vocum Microphone stays filtered."
                               : "Select Vocum Microphone in your calling or recording app.";
            if (!processorName().isEmpty()) info += "\nProcessing on " + processorName() + ".";
            if (checking_) {
                state = "Mic check";
                button = "Clear check";
                info = "Private mic check. Vocum Microphone is off.";
            } else if (muteTimer_.isActive()) {
                state = muted_ ? "Unmuting" : "Muting";
            } else if (muted_) {
                state = "Muted";
                info = "Vocum Microphone is sending silence. Press Ctrl+Shift+M in Vocum to unmute.";
            }
            break;
        case Mode::Stopping:
            state = "Stopping";
            button = "Stopping…";
            info = "Releasing the microphone…";
            break;
        }
        const bool active = mode_ == Mode::Running;
        const auto &message = issue_.isEmpty() && active ? monitorMessage_ : issue_;
        panel_->setState(state, button, info, message, active, hasTray());
        if (message != lastMessage_) {
            lastMessage_ = message;
            if (look_.dock && (look_.compact || !message.isEmpty())) fitLayout(true);
        }
        syncDialog();
        if (tray_) {
            tray_->setToolTip(vocum::appTitle() + " · " + state);
            trayMute_->setEnabled(canMute);
            trayMute_->setText(muted_ ? "Unmute microphone" : "Mute microphone");
            trayStop_->setText(checking_ ? "Clear mic check" : listenOnly_ ? "Stop listening" : "Stop filtering");
            trayStop_->setEnabled(active || mode_ == Mode::Starting);
        }
    }

    QSettings settings_{QStringLiteral("Vocum"), vocum::profileName()};
    const QIcon defaultIcon_;
    bool (*trayAvailable_)();
    vocum::Appearance look_;
    vocum::VoiceSettings voice_;
    vocum::AudioSettings startingAudio_;
    bool applyingAudio_ = false, listenOnly_ = false;
    bool cpuOnly_ = false, inputOnly_ = false, panelPreview_ = false, listenOnStart_ = false;
    bool monitorRaw_ = false, rawBeforeSettings_ = false;
    FollowUp followUp_ = FollowUp::None;
    bool listeningBeforeSettings_ = false, listeningEdited_ = false;
    QJsonObject voiceLevels_;
    vocum::Panel *panel_;
    vocum::Updates *updates_;
    vocum::SettingsDialog *dialog_ = nullptr;
    bool playbackConnected_ = false, closeToTray_ = false;
    int updateExit_ = 0, expandedHeight_ = 0;
    QSize layoutSize_, configuredSize_, previousLayoutSize_, displacedSize_;
    QElapsedTimer activation_, displacement_;
    QTimer trayCheck_;
    QSystemTrayIcon *tray_ = nullptr;
    QAction *trayStop_ = nullptr, *trayMute_ = nullptr;
    bool muted_ = false, checking_ = false;
    QTimer muteTimer_;
    QProcess search_, gpuSearch_, worker_;
    QTimer searchTimer_, gpuTimer_, stopTimer_, workerTimer_, monitorTimer_;
    QTimer loginRetry_;
    QElapsedTimer loginWait_;
    bool loginPending_;
    bool loginChangePending_ = false;
    bool monitorPending_ = false;
    Mode mode_ = Mode::Idle;
    bool scanning_ = false, listTimeout_ = false, quitAfterStop_ = false;
    QString issue_, gpu_, preferredInput_, monitorMessage_, lastMessage_;
    QByteArray workerLog_;
};

} // namespace

int main(int argc, char **argv) {
    const QByteArray flag = argc > 1 ? argv[1] : "";
    const bool namedGpu = argc == 4 && (flag == "--check" || flag == "--check-temporal" || flag == "--check-cadence") && QByteArray(argv[2]) == "--gpu";
    if (argc == 2 || namedGpu) {
        if (flag == "--version") {
            std::puts("Vocum " VOCUM_VERSION);
            return 0;
        }
        if (flag == "--help" || flag == "-h") {
            std::puts(
                "Usage: vocum [--version | --check-runtime | --check | --check-temporal | --check-cadence | --list-inputs | --list-gpus | --login | --login-filter]\n"
                "Run without arguments to open the microphone control panel.\n"
                "  --version      Print the Vocum version.\n"
                "  --check-runtime Verify both executables load and print Qt and PipeWire versions without using audio or CUDA.\n"
                "  --check [--gpu ID]          Test the default Cadence filter without using a microphone.\n"
                "  --check-cadence [--gpu ID]  Test Cadence without using a microphone.\n"
                "  --check-temporal [--gpu ID]  Test Temporal on CUDA without using a microphone.\n"
                "  --list-inputs  List available microphone inputs as JSON.\n"
                "  --list-gpus    List selectable NVIDIA GPUs, local UUIDs and PCI addresses as JSON.\n"
                "  --login        Open the control panel at login.\n"
                "  --login-filter Start filtering the saved microphone at login.");
            return 0;
        }
        if (flag == "--check-runtime" || flag == "--check" || flag == "--check-temporal" || flag == "--check-cadence" || flag == "--list-inputs" || flag == "--list-gpus") {
            const QByteArray id = namedGpu ? argv[3] : "";
            QCoreApplication app(argc, argv);
            const auto path = QFile::encodeName(enginePath());
            const char *action = flag == "--list-inputs" ? "--list" : flag.constData();
            if (namedGpu)
                execl(path.constData(), path.constData(), action, "--gpu", id.constData(), static_cast<char *>(nullptr));
            else
                execl(path.constData(), path.constData(), action, static_cast<char *>(nullptr));
            std::fprintf(stderr, "Could not start %s: %s\n", path.constData(), std::strerror(errno));
            return 1;
        }
    }
    // Diagnostic commands must never fall through to a desktop launch.
    // Only the exact login command authorizes automatic microphone use.
    const bool bound = argc == 2 && (flag == "--login-beta" || flag == "--login-filter-beta" ||
                                     flag == "--login-stable" || flag == "--login-filter-stable");
    const bool legacy = argc == 2 && flag == "--login-filter";
    for (int i = 1; i < argc; ++i) {
        const QByteArray arg = argv[i];
        if ((arg.startsWith("--") && !bound && !legacy && !(argc == 2 && arg == "--login")) || arg == "-h") {
            std::fputs("Invalid arguments. Run vocum --help for usage.\n", stderr);
            return 2;
        }
    }
    QApplication app(argc, argv);
    QApplication::setApplicationName(vocum::profileName());
    QApplication::setApplicationDisplayName(vocum::appTitle());
    QApplication::setApplicationVersion(QStringLiteral(VOCUM_VERSION));
    QApplication::setOrganizationName("Vocum");
    QApplication::setOrganizationDomain("iruixos.com");
    const bool requested = flag == vocum::loginFlag(true).toUtf8();
    if (bound && ((!requested && flag != vocum::loginFlag(false).toUtf8()) ||
                  vocum::loginMode() != (requested ? vocum::LoginMode::Filter : vocum::LoginMode::Open))) return 0;
    if (legacy && !vocum::allowLegacyFilterLogin()) return 0;
    const bool loginFilter = legacy || (bound && requested);
    vocum::bindLegacyLogin();
    const QString desktopId = vocum::inVocumFlatpak() ? vocum::flatpakId : "vocum";
    QApplication::setDesktopFileName(desktopId);
    auto *instance = vocum::claimGuiInstance();
    app.setStyle("Fusion");
    const QIcon icon(":/vocum/vocum.svg");
    const auto windowIcons = vocum::waylandIcons();
    VocumWindow window(icon, loginFilter);
    vocum::connectGuiActivation(instance, window);
    if (!loginFilter || !window.hasTray()) window.show();
    return app.exec();
}

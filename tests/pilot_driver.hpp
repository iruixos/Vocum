// Included only in the pilot's temporary source copy, never in a production binary.
#include <QDialog>
#include <QLabel>
#include <QScrollBar>
#include <QTextBrowser>
#include <QVariantAnimation>

namespace pilot {

const QString home = QDir::homePath();
QString read(const QString &name) {
    QFile file(home + "/" + name);
    if (!file.open(QFile::ReadOnly)) return {};
    return QString::fromUtf8(file.readAll()).trimmed();
}

QString version() {
    QFile file(qEnvironmentVariable("APPDIR") + "/usr/updates/build.json");
    if (!file.open(QFile::ReadOnly)) return QStringLiteral(VOCUM_VERSION);
    return QJsonDocument::fromJson(file.readAll()).object()["version"].toString();
}

void record(const QString &message) {
    QFile events(home + "/events");
    if (!events.open(QFile::WriteOnly | QFile::Append)) std::exit(98);
    events.write((version() + " " + message + "\n").toUtf8());
}

void require(bool condition, const char *reason) {
    if (condition) return;
    record("FAILED " + QString::fromUtf8(reason));
    std::fprintf(stderr, "Pilot assertion failed: %s\n", reason);
    std::exit(97);
}

void snapshot(QWidget *widget, const QString &name) {
    require(widget->grab().save(home + "/" + name + ".png"), "snapshot");
}

void start(QWidget &panel) {
    auto *poll = new QTimer(&panel);
    poll->setInterval(25);
    const auto mode = read("scenario");
    auto *dialog = panel.findChild<QDialog *>("vocumUpdates");
    auto *versionButton = panel.findChild<QAbstractButton *>("vocumVersion");
    auto *primary = panel.findChild<QPushButton *>("primary");
    auto *monitor = panel.findChild<QCheckBox *>("monitorOutput");
    auto *startup = panel.findChild<QTimer *>("updateStartup");
    auto *repeat = panel.findChild<QTimer *>("updatePeriodic");
    auto *motion = panel.findChild<QVariantAnimation *>("updatePulse");
    require(dialog && versionButton && primary && monitor && startup && repeat && motion, "panel widgets");
    auto *title = dialog->findChild<QLabel *>("updateTitle");
    auto *info = dialog->findChild<QLabel *>("status");
    auto *automatic = dialog->findChild<QCheckBox *>("automaticUpdates");
    auto *interval = dialog->findChild<QComboBox *>("updateInterval");
    auto *previews = dialog->findChild<QCheckBox *>("includePrereleases");
    auto *resume = dialog->findChild<QCheckBox *>("resumeFilter");
    auto *check = dialog->findChild<QPushButton *>("checkUpdates");
    auto *dismiss = dialog->findChild<QPushButton *>("dismissUpdates");
    auto *install = dialog->findChild<QPushButton *>("primary");
    require(title && info && automatic && interval && previews && resume && check && dismiss && install, "controls");
    require(primary != install, "panel primary");
    const bool picker = mode.startsWith("picker-");
    const bool filtering = picker || mode == "restart" || mode == "later" || mode == "stop" ||
                           mode == "tamper" || mode == "cross-profile";
    const auto initial = panel.size();
    QObject::connect(poll, &QTimer::timeout, &panel, [=, &panel, phase = 0, ticks = 0, stable = 0]() mutable {
        if (++ticks > 950) {
            record("timeout " + title->text() + " " + info->text() + " phase " + QString::number(phase));
            require(false, "timeout");
        }
        if (auto *result = panel.findChild<QDialog *>("updateConfirmation")) {
            if (!result->isVisible() || ticks < 10) return;
            require(!dialog->isVisible() && qApp->activeModalWidget() == result, "dedicated confirmation");
            require(result->width() <= panel.width() && result->height() <= panel.height(), "confirmation fits");
            require(!startup->isActive() && repeat->isActive(), "no duplicate startup check");
            auto heading = result->findChild<QLabel *>("updateTitle")->text();
            if (mode == "rollback") {
                require(heading.contains("could not start"), "recovery heading");
                record("restored");
            } else {
                require(heading == "Vocum " + version() + " installed", "new version in heading");
                auto *notes = result->findChild<QTextBrowser *>("updateNotes");
                require(notes && notes->toPlainText().startsWith("Changes for " + version()), "matching notes");
                require(!notes->toPlainText().contains("Upgrade instructions"), "user-facing section only");
                snapshot(result, "installed");
                require(notes->verticalScrollBar()->maximum() > 0, "long notes should scroll");
                require(!notes->verticalScrollBar()->value(), "long notes should start at the top");
                require(!notes->openExternalLinks() && !notes->openLinks(), "offline notes");
                if (mode == "restart" && primary->text() != "Stop filtering") return;
                if (mode == "stop" || mode == "cross-profile" || picker)
                    require(primary->text() == "Start filtering", "filter stayed off");
                require(!monitor->isChecked(), "monitor resumed unexpectedly");
                panel.resize(initial.width(), 350);
                require(result->height() <= 350 && result->width() <= panel.width(), "short confirmation fits");
                snapshot(result, "short");
                record("installed matching notes");
            }
            result->findChild<QPushButton *>("closeConfirmation")->click();
            require(!dialog->isVisible(), "no second dialog");
            panel.close();
            poll->stop();
            return;
        }
        if (mode == "settings" && phase == 6) {
            if (!dialog->isVisible()) return;
            require(automatic->isChecked() && !previews->isChecked() && interval->currentData() == 12,
                    "Settings changes applied to updater");
            require(repeat->isActive() && repeat->interval() == 12 * 3600000, "repeat applied from Settings");
            require(dialog->height() > 220 && panel.height() < 120, "dialog usable above compact Dock");
            snapshot(dialog, "updates-from-dock");
            record("Dock preferences");
            qApp->quit();
            return;
        }
        if (phase == 0) {
            if (mode == "native" || mode == "flatpak" || mode == "manual") {
                if (ticks < 8) return;
                versionButton->click();
                require(!automatic->isVisible() && !check->isVisible() && !startup->isActive(), "manual mode");
                require(info->text().contains(mode == "native" ? "package manager" :
                                             mode == "flatpak" ? "Flatpak" : "writable"), "package guidance");
                snapshot(dialog, mode);
                record("manual guidance");
                qApp->quit();
                return;
            }
            if (!automatic->isVisibleTo(dialog)) return;
            if (mode == "disabled") {
                require(!startup->isActive() && !repeat->isActive(), "opt out");
                versionButton->click();
                require(check->isEnabled() && !interval->isEnabled(), "manual still available");
                record("disabled");
                qApp->quit();
                return;
            }
            require(interval->count() == 5, "schedule options");
            if (mode == "settings") {
                auto *gear = panel.findChild<QPushButton *>("openSettings");
                require(gear && gear->isVisible() && panel.height() < 120, "compact settings button");
                for (bool commit : {false,true}) {
                    gear->click();
                    auto *settings = QApplication::activeModalWidget();
                    require(settings && settings->objectName() == "vocumSettings", "Settings open");
                    settings->findChild<QPushButton *>("navUpdates")->click();
                    auto *autoBox = settings->findChild<QCheckBox *>("settingsAutomatic");
                    auto *early = settings->findChild<QCheckBox *>("settingsPreviews");
                    auto *hours = settings->findChild<QComboBox *>("settingsInterval");
                    require(!autoBox->isChecked() && early->isChecked() && hours->currentData() == 24,
                            "stored values on settings page");
                    autoBox->click();
                    early->click();
                    hours->setCurrentIndex(hours->findData(12));
                    snapshot(settings, "settings-updates");
                    if (commit) settings->findChild<QPushButton *>("settingsUpdates")->click();
                    else settings->findChild<QPushButton *>("cancelSettings")->click();
                }
                phase = 6;
                return;
            }
            if (mode == "preferences") {
                versionButton->click();
                require(interval->currentData().toInt() == 6, "schedule fallback");
                require(startup->isActive(), "startup timer");
                automatic->click();
                require(!startup->isActive() && !repeat->isActive() && !interval->isEnabled(), "disabled timers");
                automatic->click();
                for (int h : {0, 1, 6, 12, 24}) {
                    interval->setCurrentIndex(interval->findData(h));
                    require(repeat->isActive() == (h != 0), "schedule");
                    if (h) require(repeat->interval() == h * 3600000, "timer delay");
                }
                previews->click();
                automatic->click();
                record("preferences");
                qApp->quit();
                return;
            }
            if (filtering) {
                if (primary->text() == "Start filtering" && primary->isEnabled()) primary->click();
                if (primary->text() != "Stop filtering" || !monitor->isEnabled()) return;
                if (!monitor->isChecked()) { monitor->click(); return; }
                require(read("audio").contains("monitor on"), "monitor test");
            }
            if (mode == "later") {
                require(startup->isActive() && startup->interval() == 3000, "startup schedule");
                panel.hide();
                phase = 1;
                return;
            }
            if (picker) {
                versionButton->click();
                auto *choose = dialog->findChild<QPushButton *>("chooseVersion");
                require(choose && choose->isVisible() && choose->isEnabled(), "version browser");
                choose->click();
                require(!startup->isActive() && !repeat->isActive(), "browsing pauses checks");
                phase = 10;
                return;
            }
            if (mode == "optout" || mode == "preview") {
                versionButton->click();
                if (!previews->isChecked()) previews->click();
            }
            if (mode != "quiet") {
                versionButton->click();
                require(dialog->isVisible() && !install->isDefault(), "explicit restart only");
                check->click();
                require(!startup->isActive() && !repeat->isActive(), "manual cancels timers");
            }
            phase = 2;
            return;
        }
        if (picker && phase >= 10) {
            auto *versions = dialog->findChild<QComboBox *>("updateVersions");
            auto *prepare = dialog->findChild<QPushButton *>("prepareVersion");
            if (phase <= 12) {
                if (!versions->isVisible()) return;
                const bool early = mode == "picker-preview";
                require(versions->count() == (early ? 4 : 1), "signed builds, groups and current exclusion");
                if (early) {
                    require(versions->itemText(0) == "Stable releases" && versions->itemText(2) == "Pre-releases"
                            && !(versions->model()->flags(versions->model()->index(2, 0)) & Qt::ItemIsEnabled),
                            "non-selectable headings");
                    versions->setCurrentIndex(3);
                }
                require(versions->currentText().contains("Dec 2026") &&
                        versions->currentData().toJsonObject()["prerelease"].toBool() == early,
                        "dated version from the right channel");
                require(dismiss->text() == "Back" && !install->isVisible() && !check->isVisible(), "browse actions");
                if (phase == 10) {
                    dismiss->click();
                    require(previews->isChecked() && (startup->isActive() || repeat->isActive()),
                            "Back preserves preferences");
                    dialog->findChild<QPushButton *>("chooseVersion")->click();
                } else if (phase == 11) {
                    dialog->findChild<QPushButton *>("refreshVersions")->click();
                } else {
                    require(prepare->isEnabled() && prepare->text() == "Prepare downgrade", "explicit action");
                    snapshot(dialog, mode);
                    prepare->click();
                }
                ++phase;
            } else if (phase == 13 && install->isVisible()) {
                require(title->text().startsWith("Downgrade to ") && !resume->isVisible() &&
                        !install->isDefault() && install->text().contains("downgrade"), "downgrade consent");
                require(monitor->isChecked() && !read("audio").contains("stop"), "filtering while choosing");
                snapshot(dialog, mode + "-confirm");
                dismiss->click();
                require(!dialog->isVisible() && previews->isChecked(), "Later preserves the channel");
                record("deferred " + mode.mid(7));
                versionButton->click();
                require(install->isVisible(), "reopen chosen build");
                ++phase;
                install->click();
            }
            return;
        }
        if (phase == 1 && repeat->isActive()) {
            require(!dialog->isVisible() && repeat->interval() == 21600000, "tray interval");
            require(QDir(home).rename("release", "previous"), "save stable release");
            require(QDir(home).rename("available", "release"), "publish next");
            repeat->start(40);
            record("scheduled in tray");
            phase = 2;
            return;
        }
        if (phase == 2 && versionButton->toolTip().contains("ready")) {
            require(!repeat->isActive() && !startup->isActive(), "ready pauses checks");
            if (mode == "later") {
                require(!dialog->isVisible() && motion->state() != QAbstractAnimation::Running, "hidden window");
                panel.show();
            }
            stable = ticks;
            phase = 3;
            return;
        }
        if (phase == 3 && ticks - stable > 5) {
            require(dialog->isVisible() && qApp->activeModalWidget() == dialog, "ready modal");
            require(dialog->size().boundedTo(panel.size()) == dialog->size() && panel.size() == initial, "no resize");
            require(install->isVisible() && dismiss->text() == "Later", "ready actions");
            const bool canResume = mode == "restart" || (mode == "later" && !version().contains("beta"));
            require(resume->isVisible() == canResume && !resume->isChecked(), "resume opt in");
            if (mode == "cross-profile") require(info->text().contains("stay off"), "microphone profile warning");
            require(motion->state() == (mode == "reduced" ? QAbstractAnimation::Stopped :
                                      QAbstractAnimation::Running), "motion preference");
            require(motion->loopCount() == -1, "continuous motion");
            if (filtering)
                require(monitor->isChecked() && primary->text() == "Stop filtering" && !read("audio").contains("stop"),
                        "download interrupted filtering");
            record("ready " + title->text());
            snapshot(dialog, "ready-" + mode);
            snapshot(&panel, "panel-" + mode);
            if (mode == "later" || mode == "reduced") {
                dismiss->click();
                require(!dialog->isVisible() && versionButton->toolTip().contains("ready"), "Later");
                if (mode == "later") {
                    panel.hide();
                    require(motion->state() == QAbstractAnimation::Stopped, "hidden motion");
                    panel.show();
                    require(motion->state() == QAbstractAnimation::Running, "visible motion");
                    versionButton->click();
                    require(dialog->isVisible() && !resume->isChecked(), "reopen");
                    dialog->reject();
                }
                poll->stop();
                panel.close();
                return;
            }
            if (mode == "optout") {
                require(title->text().startsWith("Pre-release"), "preview marked");
                previews->click();
                require(!install->isVisible() && !versionButton->toolTip().contains("ready") &&
                        motion->state() == QAbstractAnimation::Stopped, "opt-out clears pending offer");
                record("preview cleared");
                qApp->quit();
                return;
            }
            if (mode == "tamper") {
                const auto dirs = QDir(home).entryList({".vocum-update-*"}, QDir::Dirs | QDir::Hidden);
                require(dirs.size() == 1, "staging directory");
                QFile file(home + "/" + dirs.first() + "/pending");
                require(file.open(QFile::Append) && file.write("!") == 1, "tamper pending");
            }
            if (mode == "restart") resume->click();
            phase = 4;
            install->click();
            return;
        }
        if (title->text() == "Update unavailable") {
            if (mode == "quiet") require(!dialog->isVisible() && repeat->isActive(), "silent automatic failure");
            if (filtering) require(monitor->isChecked() && !read("audio").contains("stop"), "unsafe shutdown");
            record("error " + info->text());
            poll->stop();
            dialog->reject();
            panel.close();
        } else if (mode == "current" && phase == 2 && title->text().contains("up to date")) {
            require(!motion->state(), "no false reminder");
            record("current");
            qApp->quit();
        }
    });
    poll->start();
}
}

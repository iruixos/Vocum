#include "autostart.hpp"
#include "brandcredit.hpp"
#include "brandheader.hpp"
#include "instance.hpp"
#include "theme.hpp"
#include "updates.hpp"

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
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLinearGradient>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace {

constexpr auto themeKey = "theme";

#ifndef VOCUM_ENGINE_RELATIVE_PATH
#define VOCUM_ENGINE_RELATIVE_PATH "../lib/vocum/vocum-engine"
#endif

QString enginePath() {
    const auto adjacent = QCoreApplication::applicationDirPath() + "/vocum-engine";
    if (QFileInfo(adjacent).isExecutable()) return adjacent;
    return QDir::cleanPath(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral(VOCUM_ENGINE_RELATIVE_PATH)));
}

QLabel *label(const QString &text, const char *style) {
    auto *widget = new QLabel(text);
    widget->setTextFormat(Qt::PlainText);
    widget->setObjectName(style);
    return widget;
}

QFrame *rule() {
    auto *frame = new QFrame;
    frame->setObjectName("rule");
    frame->setFixedHeight(1);
    return frame;
}

QString errorDetail(const QByteArray &log, const QString &fallback) {
    const QString detail = QString::fromUtf8(log.right(1200)).trimmed();
    return detail.isEmpty() ? fallback : detail;
}

class SignalMeters : public QWidget {
public:
    SignalMeters() {
        setMinimumHeight(64);
        setAccessibleName("Input and filtered peak levels in dBFS");
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    void setTheme(vocum::Theme theme) {
        theme_ = theme;
        update();
    }
    void setLevels(double input, double output) {
        input_ = decibels(input);
        output_ = decibels(output);
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        drawMeter(p, 14, "Input", input_, false);
        drawMeter(p, 44, "Filtered", output_, true);
    }
private:
    static double decibels(double value) {
        return value > 0 && std::isfinite(value) ? std::clamp(20. * std::log10(value), -60., 0.) : -60.;
    }
    void drawMeter(QPainter &p, int y, const QString &name, double db, bool filtered) const {
        const int left = fontMetrics().horizontalAdvance("Filtered") + 16;
        const int right = width() - fontMetrics().horizontalAdvance("−60.0") - 16;
        using vocum::Theme;
        const int pitch = theme_ == Theme::Studio1978 ? 6 : theme_ == Theme::Synthesizer ? 8 : 10;
        const int segments = std::max(8, (right - left) / pitch);
        const qreal step = qreal(right - left) / segments;
        const qreal fraction = (db + 60.) / 60.;
        QLinearGradient gradient(left, 0, right, 0);
        const auto &colors = vocum::themeColors(theme_);
        const auto &stops = filtered ? colors.filteredMeter : colors.inputMeter;
        gradient.setColorAt(0., stops[0]);
        gradient.setColorAt(.55, stops[1]);
        gradient.setColorAt(1., stops[2]);
        p.setPen(colors.meterLabel);
        p.drawText(QRect(0, y-10, left, 20), Qt::AlignVCenter, name);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < segments; ++i) {
            p.setBrush(i + .5 < fraction * segments ? QBrush(gradient) : QBrush(colors.meterEmpty));
            const qreal x = left + i*step;
            switch (theme_) {
            case Theme::Studio1978:
                p.drawRect(QRectF(x, y-5, step-1.5, 10));
                if (i % 5 == 0) p.fillRect(QRectF(x,y-10,1,3), colors.meterLabel);
                break;
            case Theme::Sakura:
                p.drawEllipse(QPointF(x+step/2, y), 3.7, 3.7);
                break;
            case Theme::Obsidian:
                p.drawPolygon(QPolygonF{{x,y+5.}, {x+3,y-5.}, {x+step+1,y-5.}, {x+step-2,y+5.}});
                break;
            case Theme::Synthesizer:
                for (int row : {-6,-1,4}) p.drawRect(QRectF(x,y+row,step-2,3));
                break;
            case Theme::NorthernLights:
                p.drawRoundedRect(QRectF(x, y-6, step-3, 12), 3.5, 3.5);
                break;
            case Theme::DeepSpace:
                p.drawRoundedRect(QRectF(x, y-3, step-1, 6), 1, 1);
                break;
            default:
                p.drawRoundedRect(QRectF(x, y-5, step-2, 10), 2, 2);
            }
        }
        p.setPen(colors.meterValue);
        const QString value = db <= -60. ? QStringLiteral("−∞") : QString::number(db, 'f', 1);
        p.drawText(QRect(right + 3, y - 10, width() - right - 3, 20), Qt::AlignRight | Qt::AlignVCenter, value);
    }
    vocum::Theme theme_ = vocum::Theme::Dark;
    double input_ = -60., output_ = -60.;
};

enum class Mode { Idle, Starting, Running, Stopping };

class VocumWindow : public QWidget {
public:
    explicit VocumWindow(const QIcon &icon, bool loginFilter = false) : loginPending_(loginFilter) {
        theme_ = vocum::themeFromSlug(settings_.value(themeKey).toString());
        setObjectName("vocumWindow");
        // Capture the desktop typeface for the shared brand title before theming the controls.
        banner_ = new vocum::BrandHeader(theme_, this);
        vocum::applyTheme(theme_);
        setWindowTitle("Vocum Beta");
        setWindowIcon(icon);
        auto *shell = new QVBoxLayout(this);
        shell->setContentsMargins(0, 0, 0, 0);
        shell->setSpacing(0);
        shell->addWidget(banner_);

        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *body = new QWidget;
        auto *page = new QVBoxLayout(body);
        page->setContentsMargins(24, 9, 24, 10);
        page->setSpacing(9);
        scroll->setWidget(body);
        body->setAutoFillBackground(false);
        scroll->viewport()->setAutoFillBackground(false);
        shell->addWidget(scroll, 1);

        auto *filterState = new QHBoxLayout;
        filterState->addWidget(label("CUDA microphone filter · Beta 1", "subtitle"));
        filterState->addStretch();
        badge_ = label("Standby", "badge");
        filterState->addWidget(badge_, 0, Qt::AlignVCenter);
        page->addLayout(filterState);

        auto *controls = new QFrame;
        controls->setObjectName("card");
        auto *settingsLayout = new QVBoxLayout(controls);
        settingsLayout->setContentsMargins(18, 13, 18, 14);
        settingsLayout->setSpacing(8);
        auto *sourceLabel = label("Input microphone", "field");
        settingsLayout->addWidget(sourceLabel);
        auto *inputs = new QHBoxLayout;
        input_ = new QComboBox;
        input_->setPlaceholderText("Select a microphone");
        input_->setAccessibleName("Input microphone");
        input_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        input_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        sourceLabel->setBuddy(input_);
        inputs->addWidget(input_, 1);
        refresh_ = new QPushButton("Refresh");
        refresh_->setAccessibleName("Refresh microphone list");
        inputs->addWidget(refresh_);
        settingsLayout->addLayout(inputs);
        settingsLayout->addSpacing(3);
        settingsLayout->addWidget(rule());
        auto *modelLine = new QHBoxLayout;
        auto *modelLabel = label("Noise filter", "field");
        model_ = new QComboBox;
        model_->setAccessibleName("Noise filter");
        model_->setObjectName("noiseFilter");
        model_->addItem("Temporal", "temporal");
        model_->addItem("Classic · 1.2.4", "classic");
        model_->setToolTip("Temporal learns from recent sound. Classic uses the 1.2.4 model. "
                           "Stop filtering to change models.");
        model_->setCurrentIndex(settings_.value("model").toString() == "classic" ? 1 : 0);
        modelLabel->setBuddy(model_);
        modelLine->addWidget(modelLabel);
        modelLine->addStretch();
        modelLine->addWidget(model_);
        settingsLayout->addLayout(modelLine);
        auto *strengthLine = new QHBoxLayout;
        auto *strengthLabel = label("Noise suppression", "field");
        strengthLine->addWidget(strengthLabel);
        strengthLine->addStretch();
        percentage_ = label({}, "percentage");
        strengthLine->addWidget(percentage_);
        settingsLayout->addLayout(strengthLine);
        strength_ = new QSlider(Qt::Horizontal);
        strength_->setAccessibleName("Noise suppression percentage");
        strength_->setRange(0, 100);
        strength_->setPageStep(10);
        strength_->setValue(settings_.value("strength", 85).toInt());
        strengthLabel->setBuddy(strength_);
        settingsLayout->addWidget(strength_);
        auto *echoLine = new QHBoxLayout;
        echo_ = new QCheckBox("Cancel speaker echo");
        echo_->setObjectName("echoCancellation");
        echo_->setChecked(settings_.value("cancelEcho", false).toString() == "true");
        echo_->setToolTip("Use desktop playback locally to remove speaker sound picked up by the "
                          "microphone. Pauses while listening. Stop filtering to change this option.");
        echoLine->addWidget(echo_);
        echoLine->addStretch();
        echoState_ = label("Uses desktop playback", "muted");
        echoLine->addWidget(echoState_);
        settingsLayout->addLayout(echoLine);
        auto *listenLine = new QHBoxLayout;
        monitor_ = new QCheckBox("Listen to filtered microphone");
        monitor_->setObjectName("monitorOutput");
        monitor_->setToolTip("Hear the filtered microphone through your default playback device.");
        listenLine->addWidget(monitor_);
        listenLine->addStretch();
        listenLine->addWidget(label("Use headphones", "muted"));
        settingsLayout->addLayout(listenLine);
        auto *loginLine = new QHBoxLayout;
        auto *loginLabel = label("At login", "field");
        login_ = new QComboBox;
        login_->setAccessibleName("At login");
        login_->setObjectName("loginMode");
        loginLabel->setBuddy(login_);
        login_->addItem("Don’t start", int(vocum::LoginMode::Off));
        login_->addItem("Open Vocum", int(vocum::LoginMode::Open));
        login_->addItem("Start filtering", int(vocum::LoginMode::Filter));
        login_->setCurrentIndex(login_->findData(int(vocum::loginMode())));
        loginLine->addWidget(loginLabel);
        loginLine->addStretch();
        loginLine->addWidget(login_);
        settingsLayout->addLayout(loginLine);
        auto *themeLine = new QHBoxLayout;
        auto *themeLabel = label("Theme", "field");
        auto *themeSelector = new QComboBox;
        themeSelector->setAccessibleName("Theme");
        themeSelector->setObjectName("themeSelector");
        themeLabel->setBuddy(themeSelector);
        vocum::populateThemeSelector(*themeSelector, theme_);
        themeLine->addWidget(themeLabel);
        themeLine->addStretch();
        themeLine->addWidget(themeSelector);
        settingsLayout->addLayout(themeLine);
        page->addWidget(controls);

        auto *meterTitle = new QHBoxLayout;
        meterTitle->addWidget(label("Signal levels", "field"));
        meterTitle->addStretch();
        meterTitle->addWidget(label("Peak · dBFS", "muted"));
        page->addLayout(meterTitle);
        meters_ = new SignalMeters;
        meters_->setTheme(theme_);
        page->addWidget(meters_);
        page->addWidget(rule());
        auto *output = new QHBoxLayout;
        output->addWidget(label("Virtual microphone", "muted"));
        output->addStretch();
        output->addWidget(label("Vocum Microphone", "field"));
        page->addLayout(output);
        status_ = label({}, "status");
        status_->setWordWrap(true);
        status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        page->addWidget(status_);
        page->addStretch();
        auto *actions = new QHBoxLayout;
        start_ = new QPushButton;
        start_->setObjectName("primary");
        start_->setDefault(true);
        actions->addWidget(start_, 1);
        hide_ = new QPushButton("Hide to tray");
        hide_->hide();
        actions->addWidget(hide_);
        page->addLayout(actions);
        auto *credit = new vocum::BrandCredit(body);
        credit->setTheme(theme_);
        auto *footer = new QGridLayout;
        footer->setHorizontalSpacing(0);
        footer->setColumnStretch(0, 1);
        footer->setColumnStretch(2, 1);
        footer->addWidget(credit, 0, 1);
        updates_ = new vocum::Updates(this, settings_, theme_, [this](bool resume) { quitForUpdate(resume); });
        footer->addWidget(updates_->button(), 0, 2, Qt::AlignRight | Qt::AlignVCenter);
        page->addLayout(footer);

        // Only a deliberate choice can replace an unknown theme saved by a newer release.
        connect(themeSelector, &QComboBox::activated, this, [this, themeSelector, credit](int index) {
            const auto slug = themeSelector->itemData(index).toString();
            settings_.setValue(themeKey, slug);
            settings_.sync();
            const auto selected = vocum::themeFromSlug(slug);
            if (selected == theme_) return;
            theme_ = selected;
            vocum::applyTheme(theme_);
            banner_->setTheme(theme_);
            if (tray_) tray_->setIcon(vocum::trayIcon(theme_, windowIcon()));
            meters_->setTheme(theme_);
            credit->setTheme(theme_);
            updates_->setTheme(theme_);
            update();
        });

        connect(login_, &QComboBox::currentIndexChanged, this, [this] {
            auto mode = static_cast<vocum::LoginMode>(login_->currentData().toInt());
            loginChangePending_ = true;
            login_->setEnabled(false);
            vocum::requestLoginMode(mode, this, [this, mode](const QString &error) {
                loginChangePending_ = false;
                if (!error.isEmpty()) {
                    QSignalBlocker blocker(login_);
                    login_->setCurrentIndex(login_->findData(int(vocum::loginMode())));
                    QMessageBox::warning(this, "At login", error);
                } else {
                    cancelLoginStart();
                    if (mode == vocum::LoginMode::Filter && input_->currentIndex() >= 0)
                        settings_.setValue("input", input_->currentData());
                }
                renderState();
            });
        });
        connect(input_, &QComboBox::activated, this, [this] {
            cancelLoginStart();
            settings_.setValue("input", input_->currentData());
            issue_.clear();
            renderState();
        });
        connect(refresh_, &QPushButton::clicked, this, [this] { cancelLoginStart(); discover(); });
        connect(start_, &QPushButton::clicked, this, [this] {
            cancelLoginStart();
            if (mode_ == Mode::Idle) startFilter(); else stopFilter();
        });
        connect(model_, &QComboBox::currentIndexChanged, this, [this] {
            settings_.setValue("model", model_->currentData());
        });
        connect(echo_, &QCheckBox::toggled, this, [this](bool enabled) {
            settings_.setValue("cancelEcho", enabled);
        });
        connect(strength_, &QSlider::valueChanged, this, [this](int value) {
            updatePercentage();
            settings_.setValue("strength", value);
            if (mode_ == Mode::Running) command({{"strength", value}});
        });
        connect(monitor_, &QCheckBox::clicked, this, [this](bool enabled) {
            monitorPending_ = true;
            monitorMessage_.clear();
            command({{"monitor", enabled}});
            renderState();
        });
        connect(hide_, &QPushButton::clicked, this, &QWidget::hide);
        connect(input_, &QComboBox::currentIndexChanged, this, [this] {
            input_->setToolTip(input_->currentText());
        });
        configureProcesses();
        configureTray();
        updatePercentage();
        loginRetry_.setSingleShot(true);
        connect(&loginRetry_, &QTimer::timeout, this, [this] { discover(); });
        if (loginPending_) loginWait_.start();
        discover();
        setMinimumSize(body->minimumSizeHint().width() + style()->pixelMetric(QStyle::PM_ScrollBarExtent), 350);
        resize(550, std::min(840, screen()->availableGeometry().height() - 48));
    }

    bool hasTray() const { return tray_ != nullptr; }

    ~VocumWindow() override {
        // The helper also tears down its PipeWire objects when stdin closes.
        disconnect(&search_, nullptr, this, nullptr);
        disconnect(&worker_, nullptr, this, nullptr);
        search_.kill();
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
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        banner_->fitWindowHeight(event->size().height());
    }

    void paintEvent(QPaintEvent *event) override {
        QWidget::paintEvent(event);
        QPainter painter(this);
        vocum::paintThemeBackdrop(painter, rect(), theme_);
    }

    void closeEvent(QCloseEvent *event) override {
        if (updateExit_) {
            event->ignore();
            return;
        }
        if (mode_ != Mode::Idle) {
            quitAfterStop_ = true;
            stopFilter();
            event->ignore();
            return;
        }
        event->accept();
    }
private:
    void configureTray() {
        if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
        tray_ = new QSystemTrayIcon(vocum::trayIcon(theme_, windowIcon()), this);
        auto *menu = new QMenu(this);
        menu->addAction("Open Vocum Beta", this, [this] { showPanel(); });
        menu->addAction("Updates…", this, [this] { showPanel(); updates_->open(); });
        trayStop_ = menu->addAction("Stop filtering", this, [this] { stopFilter(); });
        menu->addSeparator();
        menu->addAction("Quit Vocum Beta", this, [this] {
            if (mode_ == Mode::Idle) qApp->quit();
            else { quitAfterStop_ = true; stopFilter(); }
        });
        tray_->setContextMenu(menu);
        connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) showPanel();
        });
        tray_->show();
    }

    void showPanel() { showNormal(); raise(); activateWindow(); }
    void updatePercentage() { percentage_->setText(QString::number(strength_->value()) + "%"); }

    void configureProcesses() {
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
                if (issue_.isEmpty()) issue_ = errorDetail(search_.readAllStandardError(),
                    "Microphones could not be listed. Check that PipeWire and WirePlumber are running, then refresh.");
            } else {
                const auto devices = body.value("sources").toArray();
                for (const auto device : devices) {
                    const auto fields = device.toObject();
                    const auto id = fields.value("id").toString();
                    if (!id.isEmpty())
                        input_->addItem(fields.value("name").toString(id), id);
                }
                if (input_->count()) {
                    int index = input_->findData(preferredInput_);
                    if (index < 0 && !loginPending_)
                        index = std::max(input_->findData(body.value("default").toString()), 0);
                    input_->setCurrentIndex(index);
                } else {
                    issue_ = "No input microphones found. Connect or enable a microphone, then refresh.";
                }
            }
            finishDiscovery();
        });
        connect(&worker_, &QProcess::readyReadStandardOutput, this, [this] { readEvents(); });
        connect(&worker_, &QProcess::readyReadStandardError, this, [this] {
            workerLog_ = (workerLog_ + worker_.readAllStandardError()).right(4096);
        });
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
                    exitStatus == QProcess::NormalExit && !code ? "Filtering ended. Start again to reconnect." :
                    "The filter stopped unexpectedly. Check the microphone and NVIDIA driver, then try again.");
            }
            endSession();
        });
        stopTimer_.setSingleShot(true);
        connect(&stopTimer_, &QTimer::timeout, this, [this] { worker_.kill(); });
    }

    void cancelLoginStart() {
        loginPending_ = false;
        loginRetry_.stop();
    }

    void quitForUpdate(bool resume) {
        if (quitAfterStop_ || updateExit_) return;
        // Only the supervisor's final, digest-matched request can reach this
        // path. Never restart the monitor output or change the login mode.
        const bool active = mode_ == Mode::Running || mode_ == Mode::Starting;
        const bool waiting = loginPending_ && !preferredInput_.isEmpty();
        cancelLoginStart();
        if (resume && active) settings_.setValue("input", input_->currentData());
        settings_.sync();
        updateExit_ = resume && (active || waiting) && settings_.status() == QSettings::NoError ? 43 : 42;
        if (tray_) tray_->hide();
        setEnabled(false);
        searchTimer_.stop();
        disconnect(&search_, nullptr, this, nullptr);
        if (search_.state() != QProcess::NotRunning) {
            search_.kill();
            search_.waitForFinished(1000);
        }
        if (mode_ == Mode::Idle) QCoreApplication::exit(updateExit_);
        else stopFilter();  // endSession exits only once the audio helper has finished.
    }

    void finishDiscovery(bool retryable = true) {
        scanning_ = false;
        if (loginPending_) {
            if (!preferredInput_.isEmpty() && input_->currentData().toString() == preferredInput_) {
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
                issue_ = preferredInput_.isEmpty() ? "Select a microphone to use for login filtering."
                                                   : "The saved microphone is unavailable. Reconnect it and refresh, or select another input.";
            showPanel();
        }
        renderState();
    }

    void discover() {
        if (mode_ != Mode::Idle || scanning_) return;
        preferredInput_ = !loginPending_ && input_->currentIndex() >= 0
            ? input_->currentData().toString() : settings_.value("input").toString();
        input_->clear();
        issue_.clear();
        scanning_ = true;
        listTimeout_ = false;
        renderState();
        searchTimer_.start(8000);
        search_.start(enginePath(), {"--list"});
    }

    void startFilter() {
        if (input_->currentIndex() < 0 || scanning_ || mode_ != Mode::Idle) return;
        issue_.clear();
        workerLog_.clear();
        gpu_.clear();
        mode_ = Mode::Starting;
        renderState();
        QStringList args{"--input", input_->currentData().toString(),
                         "--strength", QString::number(strength_->value()),
                         "--model", model_->currentData().toString()};
        if (echo_->isChecked()) args.append("--echo");
        worker_.start(enginePath(), args);
    }

    void command(const QJsonObject &object) {
        if (worker_.state() == QProcess::Running)
            worker_.write(QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
    }

    void stopFilter() {
        if (mode_ == Mode::Stopping || mode_ == Mode::Idle) return;
        mode_ = Mode::Stopping;
        command({{"stop", true}});
        worker_.closeWriteChannel();
        stopTimer_.start(2000);
        renderState();
    }

    void readEvents() {
        while (worker_.canReadLine()) {
            const auto evt = QJsonDocument::fromJson(worker_.readLine()).object();
            const auto type = evt.value("event").toString();
            if (type == "error") {
                issue_ = evt.value("message").toString("The audio helper reported an error.");
                renderState();
            } else if (type == "ready" && mode_ == Mode::Starting) {
                mode_ = Mode::Running;
                gpu_ = evt.value("gpu").toString();
                settings_.setValue("input", input_->currentData());
                renderState();
            } else if (type == "monitor" && mode_ == Mode::Running && evt.value("enabled").isBool()) {
                monitorPending_ = false;
                monitor_->setChecked(evt.value("enabled").toBool());
                monitorMessage_ = evt.value("message").toString();
                renderState();
            } else if (type == "levels" && mode_ == Mode::Running) {
                const bool playback = evt.value("playback").toBool();
                if (playback != playbackConnected_) {
                    playbackConnected_ = playback;
                    updateEchoState();
                }
                meters_->setLevels(evt.value("input").toDouble(), evt.value("output").toDouble());
            }
        }
    }

    void updateEchoState() {
        if (mode_ != Mode::Running || !echo_->isChecked())
            echoState_->setText("Uses desktop playback");
        else if (monitor_->isChecked())
            echoState_->setText("Paused while listening");
        else
            echoState_->setText(playbackConnected_ ? "Playback connected" : "Waiting for playback");
    }

    void endSession() {
        playbackConnected_ = false;
        stopTimer_.stop();
        mode_ = Mode::Idle;
        monitor_->setChecked(false);
        monitorPending_ = false;
        monitorMessage_.clear();
        meters_->setLevels(0., 0.);
        renderState();
        if (updateExit_) QCoreApplication::exit(updateExit_);
        else if (quitAfterStop_) qApp->quit();
        else if (!isVisible() && !issue_.isEmpty()) showPanel();
    }

    void renderState() {
        const bool idle = mode_ == Mode::Idle;
        updates_->setFiltering(loginPending_ || mode_ == Mode::Starting || mode_ == Mode::Running);
        login_->setEnabled(!scanning_ && !loginChangePending_);
        input_->setEnabled(idle && !scanning_ && input_->count() > 0);
        refresh_->setEnabled(idle && !scanning_);
        model_->setEnabled(idle);
        echo_->setEnabled(idle);
        updateEchoState();
        strength_->setEnabled(idle || mode_ == Mode::Running);
        monitor_->setEnabled(mode_ == Mode::Running && !monitorPending_);
        start_->setEnabled(mode_ != Mode::Stopping && (!idle || (input_->currentIndex() >= 0 && !scanning_)));
        hide_->setVisible(tray_ && mode_ == Mode::Running);
        QString state, button, info;
        switch (mode_) {
        case Mode::Idle:
            state = scanning_ ? "Scanning" : issue_.isEmpty() ? "Standby" : "Attention";
            button = "Start filtering";
            info = scanning_ ? "Looking for microphones…" : "Start filtering, then select Vocum Microphone in your calling or recording app.";
            if (loginRetry_.isActive()) info = "Waiting for the saved microphone…";
            break;
        case Mode::Starting:
            state = "Starting";
            button = "Cancel";
            info = "Opening the microphone and starting CUDA…";
            break;
        case Mode::Running:
            state = "Filtering";
            button = "Stop filtering";
            info = "Select Vocum Microphone in your calling or recording app.";
            if (!gpu_.isEmpty()) info += "\nProcessing on " + gpu_ + ".";
            break;
        case Mode::Stopping:
            state = "Stopping";
            button = "Stopping…";
            info = "Releasing the microphone…";
            break;
        }
        badge_->setText(state);
        const bool active = mode_ == Mode::Running;
        setStyleFlag(badge_, "active", active);
        const QString &message = issue_.isEmpty() && active ? monitorMessage_ : issue_;
        status_->setText(message.isEmpty() ? info : message);
        setStyleFlag(status_, "issue", !message.isEmpty());
        start_->setText(button);
        if (tray_) {
            tray_->setToolTip("Vocum Beta · " + state);
            trayStop_->setEnabled(active || mode_ == Mode::Starting);
        }
    }

    static void setStyleFlag(QWidget *widget, const char *property, bool value) {
        if (widget->property(property) == value) return;
        widget->setProperty(property, value);
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
        widget->update();
    }

    // Keep the original user settings location independent of release or executable name.
    QSettings settings_{QStringLiteral("Vocum"), QStringLiteral("VocumBeta")};
    vocum::BrandHeader *banner_;
    vocum::Updates *updates_;
    int updateExit_ = 0;
    vocum::Theme theme_ = vocum::Theme::Dark;
    QComboBox *input_, *login_, *model_;
    QCheckBox *monitor_, *echo_;
    QLabel *echoState_;
    bool playbackConnected_ = false;
    QSlider *strength_;
    QLabel *percentage_, *badge_, *status_;
    SignalMeters *meters_;
    QPushButton *refresh_, *start_, *hide_;
    QSystemTrayIcon *tray_ = nullptr;
    QAction *trayStop_ = nullptr;
    QProcess search_, worker_;
    QTimer searchTimer_, stopTimer_;
    QTimer loginRetry_;
    QElapsedTimer loginWait_;
    bool loginPending_;
    bool loginChangePending_ = false;
    bool monitorPending_ = false;
    Mode mode_ = Mode::Idle;
    bool scanning_ = false, listTimeout_ = false, quitAfterStop_ = false;
    QString issue_, gpu_, preferredInput_, monitorMessage_;
    QByteArray workerLog_;
};

} // namespace

int main(int argc, char **argv) {
    if (argc == 2) {
        const auto flag = QByteArray(argv[1]);
        if (flag == "--version") {
            std::puts("Vocum " VOCUM_VERSION);
            return 0;
        }
        if (flag == "--help" || flag == "-h") {
            std::puts("Usage: vocum [--version | --check | --check-classic | --list-inputs | --login | --login-filter]\n"
                      "Run without arguments to open the microphone control panel.\n"
                      "  --version      Print the Vocum version.\n"
                      "  --check        Test Temporal on CUDA without using a microphone.\n"
                      "  --check-classic Test the 1.2.4 noise filter on CUDA.\n"
                      "  --list-inputs  List available microphone inputs as JSON.\n"
                      "  --login        Open the control panel at login.\n"
                      "  --login-filter Start filtering the saved microphone at login.");
            return 0;
        }
        if (flag == "--check" || flag == "--check-classic" || flag == "--list-inputs") {
            QCoreApplication app(argc, argv);
            const auto path = QFile::encodeName(enginePath());
            const char *action = flag == "--list-inputs" ? "--list" : flag.constData();
            execl(path.constData(), path.constData(), action, static_cast<char *>(nullptr));
            std::fprintf(stderr, "Could not start %s: %s\n", path.constData(), std::strerror(errno));
            return 1;
        }
    }
    QApplication app(argc, argv);
    QApplication::setApplicationName("VocumBeta");
    QApplication::setApplicationDisplayName("Vocum Beta");
    QApplication::setApplicationVersion(QStringLiteral(VOCUM_VERSION));
    QApplication::setOrganizationName("Vocum");
    QApplication::setOrganizationDomain("iruixos.com");
    const QString desktopId = vocum::inVocumFlatpak() ? vocum::flatpakId : "vocum";
    QApplication::setDesktopFileName(desktopId);
    auto *instance = vocum::claimGuiInstance();
    app.setStyle("Fusion");
    const QIcon icon = QIcon::fromTheme(desktopId, QIcon(":/vocum/vocum.svg"));
    app.setWindowIcon(icon);
    const bool loginFilter = app.arguments().contains("--login-filter");
    VocumWindow window(icon, loginFilter);
    vocum::connectGuiActivation(instance, window);
    if (!loginFilter || !window.hasTray()) window.show();
    return app.exec();
}

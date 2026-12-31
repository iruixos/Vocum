#pragma once

#include "autostart.hpp"
#include "aero.hpp"
#include "theme.hpp"
#include "updates.hpp"
#include "engine/voice_settings.hpp"
#include <functional>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QJsonArray;
class QJsonObject;
class QLabel;
class QPushButton;
class QProgressBar;
class QSlider;
class QStackedWidget;
class QVBoxLayout;

namespace vocum {

struct AudioSettings {
    QString model = "cadence";
    int strength = 85;
    VoiceSettings voice;
    bool echo = false;
    bool operator==(const AudioSettings &) const = default;
};

struct Preferences {
    Appearance look;
    QString input;
    QString gpu;
    bool lowLatency = false;
    AudioSettings audio;
    bool closeToTray = false;
    LoginMode login = LoginMode::Off;
    bool operator==(const Preferences &) const = default;
};

class Panel;
class VoiceMeter;

class SettingsDialog final : public AeroDialog {
  public:
    SettingsDialog(QWidget *parent, Preferences saved, Updates &updates,
                   std::function<void(const Appearance &)> preview, std::function<void()> refresh,
                   std::function<void(const AudioSettings &)> previewAudio, std::function<void(bool, bool)> listen,
                   std::function<void()> scanGpus);
    void syncSession(const Panel &panel, bool scanning, bool loginBusy, bool trayAvailable, const QString &gpu);
    void syncListen(bool listening, bool available, bool canSwitch, bool raw, const QString &message);
    QString selectedInput() const;
    QString selectedGpu() const;
    bool lowLatency() const;
    void setGpus(const QJsonArray &devices);
    void setVoiceLevels(const QJsonObject &levels);
    std::function<void(const QString &)> checkAction;
    void syncCheck(bool checking, bool available, const QString &message);
    void checkProgress(const QJsonObject &event);
    Preferences choices() const;
    bool themeChosen() const { return themeChosen_; }
    void showUpdates();
    void done(int result) override;

  private:
    enum Page { AppearancePage, Themes, Microphone, Voice, Check, Startup, UpdatePage, Compatibility, About };
    QVBoxLayout *page(Page index, const QString &summary);
    void buildAppearance();
    void buildThemes();
    void buildMicrophone();
    void buildVoice();
    void buildCheck();
    void showTiming(const QJsonObject &levels);
    AudioSettings audio() const;
    void setAudio(const AudioSettings &value);
    void audioChanged(bool send = true);
    void buildStartup();
    void buildUpdates();
    void buildCompatibility();
    void buildAbout();
    void reset();
    void preview();
    void select(Page index);
    void chooseColour();
    void describe();

    Preferences saved_;
    Appearance look_;
    Updates &updates_;
    std::function<void(const Appearance &)> preview_;
    std::function<void()> refresh_;
    std::function<void(const AudioSettings &)> previewAudio_;
    std::function<void(bool, bool)> listen_;
    std::function<void()> scanGpus_;
    QButtonGroup *navigation_, *layouts_, *themes_, *modes_;
    QStackedWidget *stack_;
    QLabel *name_, *device_, *audioLock_, *trayHint_, *gpu_, *percentage_, *logo_;
    QComboBox *meters_, *input_, *gpuChoice_, *model_, *listenSource_;
    QLabel *modelHint_, *gpuHint_, *boostWarning_;
    bool gpuScanStarted_ = false;
    QCheckBox *reduced_, *echo_, *close_;
    QSlider *strength_;
    QComboBox *sensitivity_;
    QCheckBox *autoGain_, *lowCut_, *lowLatency_, *nearby_;
    QSlider *threshold_, *target_, *volume_;
    QLabel *sensitivityHint_, *opening_, *targetLevel_, *voiceStatus_, *voiceWarning_;
    QLabel *listenHint_, *outputLevel_;
    QPushButton *listenButton_, *volumeReset_;
    QPushButton *record_, *original_, *filtered_, *stopReplay_;
    QProgressBar *progress_;
    QLabel *instructions_, *results_, *timing_ = nullptr, *bufferStatus_;
    bool checking_ = false;
    VoiceMeter *voiceMeter_, *outputMeter_;
    bool loadingAudio_ = false;
    int clipWarning_ = 0;
    QPushButton *refreshButton_, *highlight_, *cpuChoice_;
    QWidget *highlightRow_, *spectrumRow_;
    QComboBox *spectrum_;
    QString draftInput_;
    bool themeChosen_ = false;
};

} // namespace vocum

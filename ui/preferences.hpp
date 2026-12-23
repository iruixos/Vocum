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
class QJsonObject;
class QLabel;
class QPushButton;
class QSlider;
class QStackedWidget;
class QVBoxLayout;

namespace vocum {

struct Preferences {
    Appearance look;
    QString input, model;
    int strength = 85;
    VoiceSettings voice;
    bool echo = false, closeToTray = false;
    LoginMode login = LoginMode::Off;
    UpdatePreferences updates;
};

class Panel;
class VoiceMeter;

class SettingsDialog final : public AeroDialog {
  public:
    SettingsDialog(QWidget *parent, Preferences saved, Updates &updates,
                   std::function<void(const Appearance &)> preview, std::function<void()> refresh);
    void syncSession(const Panel &panel, bool scanning, bool loginBusy, bool trayAvailable, const QString &gpu);
    void setVoiceLevels(const QJsonObject &levels);
    Preferences choices() const;
    bool themeChosen() const { return themeChosen_; }
    bool openUpdates() const { return openUpdates_; }

  private:
    enum Page { AppearancePage, Themes, Microphone, Filter, Voice, Startup, UpdatePage, About };
    QVBoxLayout *page(Page index, const QString &summary);
    void buildAppearance();
    void buildThemes();
    void buildMicrophone();
    void buildFilter();
    void buildVoice();
    void setVoice(const VoiceSettings &voice);
    void describeVoice();
    void buildStartup();
    void buildUpdates();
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
    QButtonGroup *navigation_, *layouts_, *themes_, *modes_;
    QStackedWidget *stack_;
    QLabel *name_, *device_, *filterHint_, *audioLock_, *filterLock_, *trayHint_, *gpu_, *percentage_, *logo_;
    QComboBox *meters_, *input_, *model_, *interval_;
    QCheckBox *reduced_, *echo_, *close_, *automatic_, *previews_;
    QSlider *strength_;
    QComboBox *sensitivity_;
    QCheckBox *autoGain_, *lowCut_;
    QSlider *threshold_, *target_;
    QLabel *sensitivityHint_, *opening_, *targetLevel_, *voiceStatus_, *voiceWarning_;
    VoiceMeter *voiceMeter_;
    int clipWarning_ = 0;
    QPushButton *refreshButton_, *highlight_;
    QWidget *highlightRow_;
    bool themeChosen_ = false, openUpdates_ = false, inputLoaded_ = false;
};

} // namespace vocum

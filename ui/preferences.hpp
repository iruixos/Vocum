#pragma once

#include "autostart.hpp"
#include "theme.hpp"
#include "updates.hpp"
#include <QDialog>
#include <functional>

class QButtonGroup;
class QCheckBox;
class QComboBox;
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
    bool echo = false, closeToTray = false;
    LoginMode login = LoginMode::Off;
    UpdatePreferences updates;
};

class Panel;

class SettingsDialog final : public QDialog {
  public:
    SettingsDialog(QWidget *parent, Preferences saved, Updates &updates,
                   std::function<void(const Appearance &)> preview, std::function<void()> refresh);
    void syncSession(const Panel &panel, bool scanning, bool loginBusy, bool trayAvailable, const QString &gpu);
    Preferences choices() const;
    bool themeChosen() const { return themeChosen_; }
    bool openUpdates() const { return openUpdates_; }

  private:
    enum Page { AppearancePage, Themes, Microphone, Filter, Startup, UpdatePage, About };
    QVBoxLayout *page(Page index, const QString &summary);
    void buildAppearance();
    void buildThemes();
    void buildMicrophone();
    void buildFilter();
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
    QPushButton *refreshButton_, *highlight_;
    QWidget *highlightRow_;
    bool themeChosen_ = false, openUpdates_ = false, inputLoaded_ = false;
};

} // namespace vocum

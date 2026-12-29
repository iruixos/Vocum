#pragma once

#include "theme.hpp"
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QPushButton;
class QSlider;
class QVBoxLayout;

namespace vocum {

class BrandCredit;
class Identity;
class Level;
class SignalArt;

class Panel final : public QWidget {
  public:
    explicit Panel(QWidget *parent = nullptr);
    void setAppearance(const Appearance &look, QWidget *version);
    bool fitWidth(int available);
    void setState(const QString &state, const QString &action, const QString &info, const QString &issue,
                  bool filtering, bool trayAvailable);
    void setEchoState(const QString &detail);
    void setLevels(double inputPeak, double filteredPeak);
    QSize preferredSize(int availableWidth) const;

    QComboBox *input, *model;
    QCheckBox *monitor, *echo;
    QSlider *strength;
    QPushButton *start, *hideButton, *collapse, *settings, *refresh, *mute;
    void setMute(bool muted, bool allowed);

  protected:
    void paintEvent(QPaintEvent *) override;

  private:
    void arrange();
    void header(QVBoxLayout *page);
    void orbit(QVBoxLayout *page);
    void dock(QVBoxLayout *page);
    void footer(QVBoxLayout *page);
    void updateAction();
    void updateMotion();
    void updateEnvelope();

    Appearance look_;
    QWidget *version_ = nullptr;
    Identity *identity_;
    SignalArt *signal_;
    Level *raw_, *filtered_, *mini_;
    BrandCredit *vocum_, *iruixos_;
    QLabel *percentage_, *amount_, *source_, *destination_, *output_, *status_;
    QFrame *line_, *divider_, *separator_;
    QString action_;
    bool trayAvailable_ = false, motion_ = false, narrow_ = false;
    int wideDockMinimum_ = 0;
};

} // namespace vocum

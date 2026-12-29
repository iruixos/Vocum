#pragma once

#include "theme.hpp"
#include <QAbstractButton>
#include <QJsonObject>
#include <QVariantAnimation>

class QCheckBox;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QDialog;

namespace vocum {

class VersionButton final : public QAbstractButton {
public:
    explicit VersionButton(QWidget *parent);
    QSize sizeHint() const override;
    void setTheme(Theme theme);
    void setRelease(const QString &installed, const QString &available, int percent = -1);
    void syncMotion();

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;

private:
    Theme theme_ = Theme::Dark;
    QString installedLabel_;
    bool ready_ = false;
    QVariantAnimation pulse_{this};
};

class UpdateView final : public QWidget {
public:
    explicit UpdateView(QWidget *parent);
    struct VersionChoice {
        QString name;
        QJsonObject offer;
        QString published;
    };
    void setVersions(const QList<VersionChoice> &choices);
    void refreshIcons();

    QLabel *title, *detail;
    QLabel *pickerNote, *pickerWarning;
    QComboBox *versions;
    QPushButton *choose, *refresh, *prepare;
    QCheckBox *legacy;
    QCheckBox *automatic, *previews, *resume, *hold;
    QComboBox *pause;
    void updatePause(const QJsonObject &policy);
    QComboBox *interval;
    QProgressBar *progress;
    QPushButton *back, *check, *later, *install, *releases;
    QWidget *preferences;
};

QDialog *updateResult(QWidget *parent, const QString &version, const QString &result);

}

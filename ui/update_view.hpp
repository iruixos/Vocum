#pragma once

#include "theme.hpp"
#include "aero.hpp"
#include <QAbstractButton>
#include <QJsonObject>
#include <QVariantAnimation>

class QCheckBox;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QScrollArea;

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

class UpdateDialog final : public AeroDialog {
public:
    explicit UpdateDialog(QWidget *parent);
    void fit();
    void reject() override;
    struct VersionChoice {
        QString name;
        QJsonObject offer;
        QString published;
    };
    void setVersions(const QList<VersionChoice> &choices);

    QLabel *title, *detail, *preferenceError;
    QLabel *pickerNote, *pickerWarning;
    QComboBox *versions;
    QPushButton *choose, *refresh, *prepare;
    QCheckBox *legacy;
    QCheckBox *automatic, *previews, *resume;
    QComboBox *interval;
    QProgressBar *progress;
    QPushButton *dismiss, *check, *install, *releases;
    QWidget *preferences;
    bool installing = false;

private:
    QScrollArea *scroll_;
};

QDialog *updateResult(QWidget *parent, const QString &version, const QString &result);
void fitResult(QDialog *dialog);

}

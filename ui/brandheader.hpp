#pragma once

#include "theme.hpp"
#include <QIcon>
#include <QSvgRenderer>
#include <QWidget>
#include <QTimer>

namespace vocum {

class BrandHeader : public QWidget {
public:
    explicit BrandHeader(Theme theme, QWidget *parent = nullptr);
    void setTheme(Theme theme);
    void fitWindowHeight(int height);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *) override;

private:
    void updateMotion();
    QTimer animation_;
    int frame_ = 0;
    const QString titleFamily_;
    Theme theme_;
    QSvgRenderer cube_;
    QSvgRenderer wordmark_;
    QIcon ribbon_;
};

}

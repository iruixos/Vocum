#pragma once

#include "theme.hpp"
#include <QIcon>
#include <QSvgRenderer>
#include <QWidget>

namespace vocum {

class BrandHeader : public QWidget {
public:
    explicit BrandHeader(Theme theme, QWidget *parent = nullptr);
    void setTheme(Theme theme);
    void fitWindowHeight(int height);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    const QString titleFamily_;
    Theme theme_;
    QSvgRenderer cube_;
    QSvgRenderer wordmark_;
    QIcon ribbon_;
};

}

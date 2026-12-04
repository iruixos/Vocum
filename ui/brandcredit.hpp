#pragma once

#include "theme.hpp"
#include <QAbstractButton>
#include <QVariantAnimation>

namespace vocum {

class BrandCredit : public QAbstractButton {
public:
    explicit BrandCredit(QWidget *parent = nullptr);
    QSize sizeHint() const override;
    void setTheme(Theme theme);

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void animateLid();

    QVariantAnimation lid_, inside_;
    Theme theme_ = Theme::Dark;
    bool hovered_ = false;
};

}

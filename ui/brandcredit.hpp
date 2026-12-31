#pragma once

#include "theme.hpp"
#include <QAbstractButton>
#include <QVariantAnimation>

namespace vocum {

class BrandCredit : public QAbstractButton {
public:
    enum class Site { Iruixos, Vocum };
    explicit BrandCredit(Site site, QWidget *parent = nullptr);
    QSize sizeHint() const override;
    void setTheme(Theme theme);

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void animateLid();

    QVariantAnimation lid_, inside_;
    const Site site_;
    Theme theme_ = Theme::Dark;
    bool hovered_ = false;
};

}

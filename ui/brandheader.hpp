#pragma once

#include <QIcon>
#include <QSvgRenderer>
#include <QWidget>

namespace vocum {

class BrandHeader : public QWidget {
public:
    explicit BrandHeader(QWidget *parent = nullptr);
    void fitWindowHeight(int height);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    const QString titleFamily_;
    QSvgRenderer cube_;
    QSvgRenderer wordmark_;
    QIcon ribbon_;
};

}

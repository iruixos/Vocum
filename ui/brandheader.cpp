#include "brandheader.hpp"

#include <QFontInfo>
#include <QLinearGradient>
#include <QPainter>
#include <algorithm>

namespace vocum {

BrandHeader::BrandHeader(QWidget *parent)
    : QWidget(parent), titleFamily_(QFontInfo(font()).family()),
      cube_(QStringLiteral(":/vocum/brand-cube.svg")),
      wordmark_(QStringLiteral(":/vocum/brand-wordmark.svg")),
      ribbon_(QStringLiteral(":/vocum/vocum-ribbon.png")) {
    setObjectName(QStringLiteral("brandHeader"));
    setAccessibleName(QStringLiteral("iruixos Vocum"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    fitWindowHeight(760);
}

void BrandHeader::fitWindowHeight(int height) {
    setFixedHeight(std::clamp(qRound(88 + (height - 660) * .28), 88, 162));
}

void BrandHeader::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    constexpr int ruleHeight = 3;
    const qreal w = width(), h = height() - ruleHeight;
    QLinearGradient background(0, h, w, 0);
    background.setColorAt(0, QColor("#141116"));
    background.setColorAt(.62, QColor("#21121c"));
    background.setColorAt(1, QColor("#331c26"));
    p.fillRect(rect(), background);

    // The mark's transparent margins let the same gradient show through its folds and around it.
    constexpr int lockupWidth = 185;
    ribbon_.paint(&p, QRect(lockupWidth, 0, width() - lockupWidth, height() - ruleHeight),
                  Qt::AlignRight | Qt::AlignVCenter);

    // Use the lockup's spacing and light title face from iruixos Theme Control and LinkWatch.
    const qreal scale = std::min(1., h / 128.);
    constexpr qreal left = 25;
    QFont title(titleFamily_);
    title.setStyleHint(QFont::SansSerif);
    title.setWeight(QFont::Light);
    title.setPixelSize(qRound(40 * scale));
    p.setFont(title);
    const int lineHeight = p.fontMetrics().height();
    const qreal top = (h - 38 * scale - lineHeight) / 2;
    cube_.render(&p, QRectF(left, top, 38 * scale, 38 * scale));
    wordmark_.render(&p, QRectF(left + 44 * scale, top + 3 * scale, 100 * scale, 29 * scale));
    p.setPen(Qt::white);
    p.drawText(QRectF(left, top + 38 * scale, w - left, lineHeight),
               Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Vocum"));

    QLinearGradient rule(0, 0, w, 0);
    rule.setColorAt(0, QColor("#f527a5"));
    rule.setColorAt(.5, QColor("#fb4a79"));
    rule.setColorAt(1, QColor("#ff923e"));
    p.fillRect(QRectF(0, h, w, ruleHeight), rule);
}

}

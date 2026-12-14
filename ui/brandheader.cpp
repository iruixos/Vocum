#include "brandheader.hpp"

#include <QFile>
#include <QFontInfo>
#include <QLinearGradient>
#include <QPainter>
#include <algorithm>

namespace vocum {

BrandHeader::BrandHeader(Theme theme, QWidget *parent)
    : QWidget(parent), titleFamily_(QFontInfo(font()).family()) {
    setTheme(theme);
    setObjectName(QStringLiteral("brandHeader"));
    setAccessibleName(QStringLiteral("iruixos Vocum"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    fitWindowHeight(760);
}

void BrandHeader::setTheme(Theme theme) {
    theme_ = theme;
    const QString variant = QStringLiteral(":/vocum/vocum-ribbon-%1.png").arg(themeSlug(theme));
    ribbon_ = QIcon(QFile::exists(variant) ? variant : QStringLiteral(":/vocum/vocum-ribbon.png"));

    // Both SVGs use the Dark brand stops. Preserve their paths and face opacities.
    const auto loadMark = [theme](QSvgRenderer &renderer, const QString &path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return;
        auto svg = file.readAll();
        const auto &original = themeColors(Theme::Dark).brand;
        const auto &accent = themeColors(theme).brand;
        for (size_t i = 0; i < original.size(); ++i)
            svg.replace(original[i].name().toLatin1(), accent[i].name().toLatin1());
        renderer.load(svg);
    };
    loadMark(cube_, QStringLiteral(":/vocum/brand-cube.svg"));
    loadMark(wordmark_, QStringLiteral(":/vocum/brand-wordmark.svg"));
    update();
}

void BrandHeader::fitWindowHeight(int height) {
    setFixedHeight(std::clamp(qRound(88 + (height - 660) * .28), 88, 162));
}

void BrandHeader::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    constexpr int ruleHeight = 3;
    const qreal w = width(), h = height() - ruleHeight;
    const auto &colors = themeColors(theme_);
    QLinearGradient background(0, h, w, 0);
    background.setColorAt(0, colors.header[0]);
    background.setColorAt(.62, colors.header[1]);
    background.setColorAt(1, colors.header[2]);
    p.fillRect(rect(), background);
    p.save();
    if (theme_ == Theme::Aero) p.setOpacity(.6);
    paintThemeBackdrop(p, rect().adjusted(0, 0, 0, -ruleHeight), theme_);
    p.restore();

    // The mark's transparent margins let the same gradient show through its folds and around it.
    constexpr int lockupWidth = 185;
    const int inset = theme_ == Theme::Aero ? qRound(h * .09) : 0;
    ribbon_.paint(&p, QRect(lockupWidth, 0, width() - lockupWidth - inset, height() - ruleHeight),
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
    p.setPen(theme_ == Theme::Dark ? QColor(Qt::white) : colors.ink);
    p.drawText(QRectF(left, top + 38 * scale, w - left, lineHeight),
               Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Vocum"));

    QLinearGradient rule(0, 0, w, 0);
    rule.setColorAt(0, colors.brand[0]);
    rule.setColorAt(.5, colors.brand[1]);
    rule.setColorAt(1, colors.brand[2]);
    p.fillRect(QRectF(0, h, w, ruleHeight), rule);
}

}

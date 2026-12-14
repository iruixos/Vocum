#include "brandheader.hpp"

#include <QFile>
#include <QFontInfo>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QApplication>
#include <QStyleHints>
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
#include <QAccessibilityHints>
#endif
#include <algorithm>
#include <cmath>
#include <numbers>

namespace vocum {
namespace {

// Work in a 550 by 112 design space. The brand marks are painted afterwards
// at their native aspect ratios. One complete animation takes 24 seconds.
void paintScene(QPainter &p, Theme theme, qreal phase, qreal w, qreal h, const QRectF &slot) {
    // Let the backgrounds bleed to the edges, but fit the illustrations
    // between the wordmark and ribbon without stretching the circular planet.
    const auto place = [&](qreal center, qreal span, bool keepAspect = false) {
        const qreal scale = std::min(h/112., slot.width()/span);
        p.resetTransform();
        p.translate(slot.center().x(), theme == Theme::Sakura ? 56*scale : h/2);
        p.scale(scale, keepAspect ? scale : h/112.);
        p.translate(-center, -56.);
    };
    p.scale(w/550., h/112.);
    const qreal t = phase * 2 * std::numbers::pi;
    p.setPen(Qt::NoPen);
    switch (theme) {
    case Theme::Studio1978: {
        // Fine walnut grain and a backlit tuning scale.
        for (int i = 0; i < 46; ++i) {
            const int y = i * 3 - 10;
            QPainterPath grain;
            grain.moveTo(0, y);
            grain.cubicTo(285, y + 12 * std::sin(i * .42), 300, y - 20 * std::sin(i * .23), 550, y);
            p.setPen(QPen(QColor(231, 151, 77, 12 + (i * 23) % 19), .8));
            p.drawPath(grain);
        }
        place(275, 194);
        const qreal lamp = 275 + 64 * std::sin(t);
        QRadialGradient amber(lamp, 55, 85);
        amber.setColorAt(0, QColor(255, 159, 46, 65));
        amber.setColorAt(1, Qt::transparent);
        p.fillRect(QRect(160, 0, 230, 112), amber);
        for (int i = 0; i < 45; ++i) {
            const int x = 187 + i * 4;
            const int h = i % 5 == 2 ? 16 : 6;
            const int light = std::max(0., 110 - std::abs(lamp - x));
            p.fillRect(x, 66 - h, 1, h, QColor(255, 209, 135, 32 + light));
        }
        break;
    }
    case Theme::Sakura: {
        place(280, 260, true);
        QPainterPath branch;
        branch.moveTo(170,-8);
        branch.cubicTo(228,8,216,31,331,38);
        branch.moveTo(235,21);
        branch.quadTo(245,38,280,54);
        branch.moveTo(278,33);
        branch.quadTo(300,29,315,17);
        p.setPen(QPen(QColor(105,42,71,97), 1.8, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(branch);
        QPainterPath petal;
        petal.moveTo(0,0);
        petal.cubicTo(-6,-5,-4,-11,-1,-11);
        petal.lineTo(0,-9.5);
        petal.cubicTo(5,-14,6,-4,0,0);
        p.setPen(Qt::NoPen);
        for (QPoint pos : {QPoint(206,9), {235,23}, {261,41}, {280,54}, {301,25}, {325,39}}) {
            p.save();
            p.translate(pos);
            p.rotate(pos.x());
            for (int i = 0; i < 5; ++i) {
                p.rotate(72);
                p.fillPath(petal, i % 2 ? QColor("#fff5fb") : QColor("#ffafca"));
            }
            p.setBrush(QColor("#c2547b"));
            p.drawEllipse(QPointF(), 2, 2);
            p.restore();
        }
        for (int i=0; i<11; ++i) {
            const qreal y = std::fmod(phase * (1 + i%2) + i * .379, 1.);
            p.save();
            p.translate(175 + (i*67)%220 + 12*std::cos(t*2 + i), 140*y - 14);
            p.rotate(360*y + i*63);
            p.scale(.55 + (i%3)*.2, .8);
            p.fillPath(petal, QColor(228, 85, 136, 97));
            p.restore();
        }
        break;
    }
    case Theme::Obsidian: {
        for (int i=0; i<9; ++i) {
            const int x = 140+i*40;
            p.setBrush(QColor(112, 90, 113, 12 + i%4*9));
            p.drawPolygon(QPolygon{{x,-1},{x+94,0},{x-44,113},{x+15,44}});
        }
        place(264, 142);
        QLinearGradient ruby(170,0,365,85);
        ruby.setColorAt(0, Qt::transparent);
        ruby.setColorAt(.5 + .32*std::sin(2*t), QColor(255,46,77,194));
        ruby.setColorAt(1, Qt::transparent);
        p.setPen(QPen(ruby,1.5));
        p.drawPolyline(QPolygon{{324,-1},{274,41},{296,41},{203,113}});
        p.drawPolyline(QPolygon{{264,67},{238,68},{200,91}});
        break;
    }
    case Theme::Synthesizer: {
        place(277, 250, true);
        p.setPen(QColor(142,187,201,18));
        for (int x=165; x<400; x+=14) p.drawLine(x,15,x,98);
        for (int y=15; y<=98; y+=14) p.drawLine(165,y,389,y);
        p.setBrush(Qt::NoBrush);
        for (int channel=0; channel<3; ++channel) {
            QPainterPath wave;
            wave.moveTo(157,56);
            for (int i=0; i<=240; i+=2) {
                const qreal gain = std::sin(std::numbers::pi*i/240.);
                wave.lineTo(157+i, 56 + 29*gain*gain*std::sin(i*.076 + t*(channel+1) + channel*2.1));
            }
            QColor color = themeColors(theme).brand[channel];
            color.setAlpha(180);
            p.setPen(QPen(color, 1.4));
            p.drawPath(wave);
        }
        break;
    }
    case Theme::NorthernLights: {
        for (int x = 115; x < 550; x+=2) {
            const qreal y = 60 + 14*std::sin(x*.035+t) + 11*std::cos(x*.047-t);
            QLinearGradient rays(0,y-70,0,y+10);
            rays.setColorAt(0, Qt::transparent);
            rays.setColorAt(.47, QColor(144,111,255,75));
            rays.setColorAt(.86, QColor(74,255,180,129+(x*17)%54));
            rays.setColorAt(1, Qt::transparent);
            p.setOpacity(std::clamp((x-115)/90.,0.,1.)*.83);
            p.fillRect(x,0,2,112,rays);
        }
        p.setOpacity(1);
        p.setBrush(QColor(8,20,46,145));
        p.drawPolygon(QPolygon{{84,112},{146,91},{166,95},{218,71},{250,86},{279,73},{332,98},{394,74},{487,112}});
        p.setBrush(QColor("#071b27"));
        p.drawPolygon(QPolygon{{88,112},{149,101},{195,103},{249,91},{275,95},{333,80},{419,112}});
        break;
    }
    case Theme::DeepSpace: {
        QRadialGradient nebula(286,68,111);
        nebula.setColorAt(0,QColor(78,87,255,122));
        nebula.setColorAt(1,Qt::transparent);
        p.fillRect(0,0,550,112,nebula);
        for (int i=1; i<=95; ++i) {
            const qreal radius = i%13 == 0 ? 1.25 : .63;
            p.setBrush(QColor(198,224,255,125 + int(96*std::sin(i + t*3))));
            p.drawEllipse(QPointF(137 + (i*131)%413, (i*59+i*i)%113), radius, radius);
        }
        place(286, 148, true);
        p.translate(286,55);
        p.rotate(-19);
        QRadialGradient planet(-10,-14,39);
        planet.setColorAt(0, QColor("#a5d5ff"));
        planet.setColorAt(.25, QColor("#5274dc"));
        planet.setColorAt(.75, QColor("#1b1a52"));
        planet.setColorAt(1, QColor("#0e1437"));
        p.setBrush(planet);
        p.drawEllipse(QPointF(),22,22);
        p.setPen(QPen(QColor(159,184,255,155),1.4));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(-46,-7,92,14), 154*16, 232*16);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#effaff"));
        p.drawEllipse(QPointF(68*std::cos(t), 29*std::sin(t)),2,2);
        break;
    }
    default: break;
    }
}

} // namespace

BrandHeader::BrandHeader(Theme theme, QWidget *parent)
    : QWidget(parent), titleFamily_(QFontInfo(font()).family()) {
    animation_.setInterval(83);
    connect(&animation_, &QTimer::timeout, this, [this] {
        frame_ = (frame_ + 1) % 288;
        update();
    });
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    connect(QApplication::styleHints()->accessibility(), &QAccessibilityHints::motionPreferenceChanged,
            this, &BrandHeader::updateMotion);
#endif
    setTheme(theme);
    setObjectName(QStringLiteral("brandHeader"));
    setAccessibleName(QStringLiteral("iruixos Vocum"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    fitWindowHeight(760);
}

void BrandHeader::setTheme(Theme theme) {
    theme_ = theme;
    frame_ = 0;
    updateMotion();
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

void BrandHeader::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    updateMotion();
}

void BrandHeader::hideEvent(QHideEvent *event) {
    animation_.stop();
    QWidget::hideEvent(event);
}

void BrandHeader::updateMotion() {
    if (hasHeaderScene(theme_) && isVisible() && allowsMotion(*this)) animation_.start();
    else animation_.stop();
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
    const int artHeight = qRound(hasHeaderScene(theme_) ? std::min(h, w * .245) : h);
    const qreal scale = std::min(1., artHeight / 128.);
    constexpr int lockupWidth = 185;
    const qreal start = 25 + 144*scale + 6;
    const qreal end = w - std::min(w-lockupWidth, artHeight*1.5)*.87;
    if (end > start) paintScene(p, theme_, frame_/288., w, h, QRectF(start,0,end-start,h));
    p.restore();

    // The mark's transparent margins let the same gradient show through its folds and around it.
    const int inset = theme_ == Theme::Aero ? qRound(h * .09) : 0;
    ribbon_.paint(&p, QRect(lockupWidth, (h-artHeight)/2, width() - lockupWidth - inset, artHeight),
                  Qt::AlignRight | Qt::AlignVCenter);

    // Use the lockup's spacing and light title face from iruixos Theme Control and LinkWatch.
    constexpr qreal left = 25;
    QFont title(titleFamily_);
    title.setStyleHint(QFont::SansSerif);
    title.setWeight(QFont::Light);
    switch (theme_) {
    case Theme::Studio1978:
        title.setFamilies({"Fira Sans", "Liberation Sans", titleFamily_});
        title.setWeight(QFont::DemiBold);
        title.setItalic(true);
        break;
    case Theme::Sakura:
        title.setFamilies({"Noto Serif", "Liberation Serif", "DejaVu Serif", titleFamily_});
        title.setWeight(QFont::Normal);
        break;
    case Theme::Obsidian:
        title.setWeight(QFont::Bold);
        title.setLetterSpacing(QFont::AbsoluteSpacing, -.65);
        break;
    case Theme::Synthesizer:
        title.setFamilies({"Fira Sans Condensed", "Liberation Sans", titleFamily_});
        title.setWeight(QFont::Black);
        break;
    case Theme::NorthernLights:
        title.setFamilies({"Lato", "Noto Sans", titleFamily_});
        title.setLetterSpacing(QFont::AbsoluteSpacing, 1.1);
        break;
    case Theme::DeepSpace:
        title.setWeight(QFont::Medium);
        title.setLetterSpacing(QFont::AbsoluteSpacing, 2.);
        break;
    default: break;
    }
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

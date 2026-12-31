#include "art.hpp"
#include "instruments.hpp"

#include <QHash>
#include <QPainterPath>
#include <QPixmapCache>
#include <QSvgRenderer>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace vocum {
namespace {

// Vocum’s line icons and their square-ended Developer variants, in Glyph order.
struct Path {
    const char *normal, *angular;
};
constexpr Path paths[] = {
    {"M9 5a3 3 0 0 1 6 0v6a3 3 0 0 1-6 0zM5 10v1a7 7 0 0 0 14 0v-1M12 18v4M9 22h6",
     "M9 3h6v11H9zM5 9v5l3 3h8l3-3V9M12 17v4M8 21h8"}, // mic
    {"M3 3l18 18M9 5a3 3 0 0 1 6 0v6M9 10v1a3 3 0 0 0 5 2M5 10v1a7 7 0 0 0 11 6M19 10v1l-.5 2M12 18v4M9 22h6",
     "M3 3l18 18M9 5V3h6v8M9 10v4h4M5 10v4l3 3h7M19 9v4M12 17v4M8 21h8"}, // muted
    {"M3 16v-4a9 9 0 0 1 18 0v4M3 14a2 2 0 0 1 2-2h2v9H5a2 2 0 0 1-2-2ZM21 14a2 2 0 0 0-2-2h-2v9h2a2 2 0 0 0 2-2Z",
     "M3 15V8l5-5h8l5 5v7M3 13h5v8H3zM16 13h5v8h-5z"}, // listen
    {"M3 9h4l5-5v16l-5-5H3zM15.5 8.5q3.5 3.5 0 7M18.5 5q7 7 0 14",
     "M3 9h4l5-5v16l-5-5H3zM15 9l3 3-3 3M18 6l5 6-5 6"},                              // echo
    {"M3 12h2m3-5v10m4-14v18m4-15v12m4-8v4", "M3 10v4m4-8v12m5-16v20m5-15v10m4-7v4"}, // output
    {"M2 12h1.5M6 8v8m3-12v16m3-13v10m3-15v20m3-14v8m3-6v4",
     "M3 10v4M7 6v12M11 2v20M15 5v14M19 8v8M23 10v4"},                         // waveform
    {"M12 2v10M6.5 5a9 9 0 1 0 11 0", "M12 2v10M7 5 3 9v8l4 4h10l4-4V9l-4-4"}, // power
    {"M3 10a9 9 0 0 1 15-4l2.5 3M21 4v5h-5M21 14a9 9 0 0 1-15 4l-2.5-3M3 20v-5h5",
     "M3 12V7l4-4h9l5 5M21 2v6h-6M21 12v5l-4 4H8l-5-5M3 22v-6h6"},                          // refresh
    {"M6 4 19 12 6 20Z", "M5 3 21 12 5 21Z"},                                               // play
    {"M5 6.5Q5 5 6.5 5h11Q19 5 19 6.5v11q0 1.5-1.5 1.5h-11Q5 19 5 17.5Z", "M4 4h16v16H4Z"}, // stop
    {"m6 9 6 6 6-6", "m6 9 6 6 6-6"},                                                       // down
    {"m6 15 6-6 6 6", "m6 15 6-6 6 6"},                                                     // up
    {"M4 12.5 9.5 18 20 6", "M3 12l6 6L21 6"},                                              // check
    {"M12 3v12m-5-5 5 5 5-5M3 15v4a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2v-4",
     "M12 2v13l5-5m-5 5-5-5M3 15v6h18v-6"}, // tray
    {"M9.9 2h4.2l.6 2.5 1.9.8 2.2-1.4 2.9 3-1.4 2.2.7 1.8 2.2.6v3.8l-2.5.6-.7 1.7 1.2 2.2-2.9 2.9-2.2-1.4-1.9.7-.5 "
     "2.5H9.6L9 22l-1.8-.8L5 22.4l-2.9-2.9 1.3-2.2-.7-1.8-2.5-.6V11l2.5-.6.7-1.8L2.2 6.5l2.9-2.8L7.3 5l1.9-.7Z "
     "M15.7 13a4 4 0 1 1-8 0 4 4 0 1 1 8 0",
     "M9 3h6v3l3-1 3 4-2 3 2 3-3 4-3-1v3H9v-3l-3 1-3-4 2-3-2-3 3-4 3 1zM9 9h6v6H9z"}, // gear
    {"M21.5 12a9.5 9.5 0 1 1-19 0 9.5 9.5 0 0 1 19 0ZM12 11v6m0-10v.5",
     "M7 3h10l4 4v10l-4 4H7l-4-4V7zM12 6v3m0 2v7"}, // info
    {"M12 3a9 9 0 1 0 0 18c2 0 2.8-1.5 1.8-3-1.7-2.8.4-4.1 2.2-4.1h2.2C24 13.9 21.6 3 12 3ZM7.5 9v.2M12 6.8V7M16.5 "
     "8.5v.2M6.6 13.5v.2",
     "M3 7l4-4h10l4 4v5h-7l-2 2v7H7l-4-4ZM8 7v3m5-5v3m4-1v3"}, // palette
    {"M3 3h6v15a3 3 0 0 1-6 0ZM9 11l7-7 4 4L9 19M6 21h15v-6h-8M6 18v-.2",
     "M3 3h6v18H3zM10 11l7-7 4 4-11 11M10 21h11v-5h-4"},                                        // swatch
    {"M12 3v12l5-5M12 15l-5-5M3 16v4h18v-4", "M12 3v12l5-5M12 15l-5-5M3 16v4h18v-4"},           // update
    {"M5 10h14v11H5zm3 0V7a4 4 0 0 1 8 0v3m-4 4v3", "M4 10h16v11H4zm4 0V5l2-2h4l2 2v5m-4 3v5"}, // lock
    {"M5 5h14v14H5zm4 4h6v6H9ZM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3",
     "M5 5h14v14H5zm4 4h6v6H9ZM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3"}, // chip
    {"M12 2 4 5v6c0 5 3 8 8 11 5-3 8-6 8-11V5Zm-4 9 3 3 5-5",
     "M12 2 4 5v10l8 7 8-7V5ZM8 11l3 3 5-5"}, // stable
    {"M12 2 2 7l10 5 10-5ZM2 12l10 5 10-5M2 17l10 5 10-5",
     "M12 2 2 7l10 5 10-5ZM2 12l10 5 10-5M2 17l10 5 10-5"}, // pre-release
};

void city(QPainter &p, const QRectF &where, const QColor &ground) {
    static const QPixmap skyline(":/vocum/skyline.png");
    const auto w = where.width(), h = where.height();
    if (w < 1 || h < 1) return;
    const qreal span = std::min(qreal(skyline.width()), w / h * 390.);
    p.save();
    p.translate(where.topLeft());
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawPixmap(QRectF(0, 0, w, h), skyline, QRectF((skyline.width() - span) * .61, 268, span, 405));
    QLinearGradient mist(0, 0, 0, h);
    QColor transparent = ground;
    transparent.setAlpha(0);
    mist.setColorAt(0, ground);
    mist.setColorAt(.54, transparent);
    mist.setColorAt(.91, transparent);
    mist.setColorAt(1, ground);
    p.fillRect(QRectF(0, 0, w, h), mist);
    const qreal cut = h * .23;
    p.setBrush(ground);
    p.setPen(Qt::NoPen);
    p.drawPolygon(QPolygonF{{0, 0}, {cut, 0}, {0, h * .7}});
    p.drawPolygon(QPolygonF{{w, h}, {w - cut, h}, {w, h * .3}});
    p.setPen(QPen(QColor("#dc0c02"), 2));
    p.drawLine(QPointF(0, h * .7), QPointF(cut, 0));
    p.drawLine(QPointF(w - cut, h), QPointF(w, h * .3));
    p.restore();
}

// Keep wave geometry independent of audio notification rate. The envelope
// moves only in response to real peak events. It is not a recorded waveform.
using Filaments = std::array<QPainterPath, 15>;
Filaments strands(bool halo) {
    Filaments paths;
    constexpr auto turn = 2 * std::numbers::pi;
    for (int i = 0; i < 15; ++i) {
        const double phase = i / 14.;
        for (int x = 0; x <= 440; x += 2) {
            const double f = x / 440., a = turn * f;
            const double y =
                halo ? (33 * std::pow(std::cos(2.4 * (f - .5)), .65) + 7) *
                               (.7 * std::cos(3 * a + phase * 1.9 - .35) + .48 * std::sin(6 * a - phase * .9)) +
                           (phase - .5) * 37 * std::cos(f * 13.3)
                     : 100 * (.07 + .34 * std::pow(std::abs(std::sin(a)), 1.2)) *
                           (.62 * std::sin(4.5 * a + phase * 2) + .21 * std::sin(9 * a - phase * 1.1) +
                            (.5 - phase) * .8);
            if (x)
                paths[i].lineTo(x, y);
            else
                paths[i].moveTo(x, y);
        }
    }
    return paths;
}
} // namespace

QIcon glyph(Glyph id, const QColor &ink, int size) {
    const auto &path = paths[static_cast<int>(id)];
    const bool angular = currentStyle().developer();
    const QString key = QString("vocum/%1/%2/%3/%4").arg(int(id)).arg(ink.name()).arg(size).arg(angular);
    QPixmap pixmap;
    if (!QPixmapCache::find(key, &pixmap)) {
        const bool filled = id == Glyph::Play || id == Glyph::Stop;
        const QString svg =
            QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='-1 -1 26 26'>"
                           "<path fill='%1' stroke='%2' stroke-width='%3' stroke-linejoin='%4' stroke-linecap='%5' "
                           "d='%6'/></svg>")
                .arg(filled ? ink.name() : QString("none"), ink.name(), angular ? "2.8" : "1.9",
                     angular ? "miter" : "round", angular ? "butt" : "round", angular ? path.angular : path.normal);
        QSvgRenderer renderer(svg.toUtf8());
        pixmap = QPixmap(size * 3, size * 3);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        renderer.render(&p);
        p.end();
        pixmap.setDevicePixelRatio(3);
        QPixmapCache::insert(key, pixmap);
    }
    QIcon icon(pixmap);
    icon.addPixmap(pixmap, QIcon::Disabled);
    return icon;
}

QBrush ramp(const QRectF &r, const std::array<QColor, 3> &stops) {
    if (stops[0] == stops[1] && stops[1] == stops[2]) return QBrush(stops[0]);
    QLinearGradient g(r.topLeft(), r.topRight());
    for (int i = 0; i < 3; ++i)
        g.setColorAt(i / 2., stops[i]);
    return QBrush(g);
}

void diamond(QPainter &p, QPointF center, qreal r) {
    const auto x = center.x(), y = center.y();
    p.drawPolygon(QPolygonF{{x, y - r}, {x + r, y}, {x, y + r}, {x - r, y}});
}

void paintMark(QPainter &p, const QRectF &area, const ThemeSpec &s) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (s.id == Theme::Skyline || s.developer()) {
        // A sharply cut double V reads at the same proportions as the ribbon.
        const qreal scale = std::min(area.width() / 100., area.height() / 64.);
        p.translate(area.center());
        p.scale(scale, scale);
        p.translate(-50, -32);
        p.setPen(Qt::NoPen);
        if (s.developer()) {
            p.setBrush(s.selection);
            p.drawRect(QRectF(0, 0, 100, 64));
            p.setPen(QPen(s.buttonInk(), 7, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
            p.drawPolyline(QPolygonF{{12, 14}, {50, 52}, {88, 14}});
            p.drawPolyline(QPolygonF{{33, 14}, {50, 31}, {67, 14}});
        } else {
            p.setBrush(s.colors.brand[0]);
            p.drawPolygon(QPolygonF{{0, 4}, {17, 4}, {50, 48}, {84, 0}, {100, 0}, {56, 64}, {44, 64}});
            p.setBrush(s.hotInk);
            p.drawPolygon(QPolygonF{{23, 4}, {36, 4}, {50, 23}, {67, 0}, {80, 0}, {50, 40}});
        }
    } else {
        const QString suffix = s.id == Theme::Dark ? "" : "-" + themeSlug(s.id);
        const QString file = ":/vocum/vocum-ribbon" + suffix + ".png";
        static QHash<QString, QIcon> icons;
        if (!icons.contains(file)) {
            // The gallery loads every variant together. A 512 px copy covers
            // the largest Dock and tray renders without retaining four 6 MiB originals.
            if (s.id == Theme::Spectrum) {
                // Follow the original ribbon's folds. Build once at icon resolution.
                auto ribbon = QImage(":/vocum/vocum-ribbon.png").scaledToWidth(512, Qt::SmoothTransformation)
                                  .convertToFormat(QImage::Format_ARGB32_Premultiplied);
                QPainter tint(&ribbon);
                tint.setCompositionMode(QPainter::CompositionMode_SourceAtop);
                tint.setOpacity(.78);
                tint.fillRect(ribbon.rect(), spectrumGradient({414, 180}, {112, 300}));
                tint.end();
                icons.insert(file, QIcon(QPixmap::fromImage(ribbon)));
            } else if (s.instrument()) {
                const QImage ribbon(file);
                icons.insert(file, QIcon(QPixmap::fromImage(ribbon.scaledToWidth(512, Qt::SmoothTransformation))));
            } else {
                icons.insert(file, QIcon(file));
            }
        }
        // The original PNGs include transparent margins around the ribbon.
        const auto pad = area.width() * .145;
        icons[file].paint(&p, area.adjusted(-pad, -pad, pad, pad).toRect());
    }
    p.restore();
}

void paintSound(QPainter &p, const QRectF &area, const ThemeSpec &s, bool orbit, qreal level) {
    if (area.isEmpty()) return;
    p.save();
    p.setClipRect(area, Qt::IntersectClip);
    p.setRenderHint(QPainter::Antialiasing);
    if (s.instrument()) {
        paintInstrumentField(p, area, s, orbit, level);
    } else if (s.id == Theme::Skyline) {
        const qreal h = qMin(area.height(), area.width() / 2.9);
        city(p, QRectF(area.left(), area.center().y() - h * .5, area.width(), h), s.page);
    } else if (s.developer()) {
        const auto mid = area.center().y();
        const auto step = qMax(4., area.width() / 48);
        const qreal height = qMin(46., area.height() * .4);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 48; ++i) {
            const auto amp = (.15 + .85 * std::pow(std::sin(i * .41), 2)) * std::abs(std::sin(1.1 + i * .57));
            const auto h = qMax(2., amp * height * (.74 + .26 * level));
            const auto x = area.left() + step * i;
            p.fillRect(QRectF(x, mid - height, step - 2, height * 2), s.softLine);
            p.fillRect(QRectF(x, mid - h, step - 2, h * 2), i % 4 ? s.colors.muted : s.hotInk);
        }
    } else {
        static const auto halo = strands(true), band = strands(false);
        const auto &paths = orbit ? halo : band;
        p.translate(area.left(), area.center().y());
        const auto scale = (orbit ? area.height() / 232. : area.height() / 100.) * (.9 + level * .14);
        p.scale(area.width() / 440., scale);
        const auto gradient = ramp(QRectF(0, 0, 440, 100),
                                   s.id == Theme::Aero && orbit ? s.colors.brand : s.colors.filteredMeter);
        for (int i = 0; i < 15; ++i) {
            p.setOpacity(.13 + (1 - i / 14.) * .63);
            QPen pen(gradient, i == 1 ? 1.55 : 1.);
            pen.setCosmetic(false);
            p.setPen(pen);
            p.drawPath(paths[i]);
        }
    }
    p.restore();
}

void paintGallery(QPainter &p, const QRectF &r, const ThemeSpec &s) {
    p.save();
    p.setClipRect(r, Qt::IntersectClip);
    p.fillRect(r, ramp(r, s.colors.header));
    if (s.id == Theme::Skyline) p.fillRect(r, s.page);
    if (s.id == Theme::Synthesizer || s.id == Theme::Vapourwave) {
        const bool synth = s.id == Theme::Synthesizer;
        p.setPen(QPen(synth ? QColor(255, 255, 255, 21) : QColor(255, 112, 224, 55), synth ? 4 : 1));
        for (double x = r.left(); x < r.right() + 40; x += synth ? 11 : 20)
            p.drawLine(QPointF(x, r.top()), QPointF(synth ? x : x - 30, r.bottom()));
    } else if (s.id == Theme::NorthernLights) {
        QLinearGradient glow(r.topLeft(), r.bottomRight());
        glow.setColorAt(0, QColor("#3b4a88"));
        glow.setColorAt(.4, QColor("#006654"));
        glow.setColorAt(1, QColor("#4c4685"));
        p.fillRect(r, glow);
    } else if (s.id == Theme::RetroTerminal || s.id == Theme::Aero) {
        paintThemeBackdrop(p, r.toRect(), s.id);
    }
    paintSound(p, r, s, false);
    auto h = r.height() * .79;
    paintMark(p, QRectF(r.center().x() - .78 * h, r.center().y() - .54 * h, h * 1.56, h), s);
    p.fillRect(QRectF(r.left(), r.bottom() - 4, r.width(), 4),
               s.id == Theme::Spectrum ? QBrush(spectrumGradient(r.topLeft(), r.topRight()))
                                       : ramp(r, s.id == Theme::Skyline || s.developer() ? s.colors.brand
                                                                                        : s.colors.filteredMeter));
    p.restore();
}

void paintMeter(QPainter &p, const QRectF &r, bool filtered, double fraction, bool continuous) {
    if (r.isEmpty()) return;
    const auto &s = currentStyle();
    const auto &c = s.colors;
    auto fill = ramp(r, filtered ? c.filteredMeter : c.inputMeter);
    if (filtered && s.id == Theme::Mastering) {
        // Fixed to the full scale, independent of the current level and segment count.
        QLinearGradient scale(r.topLeft(), r.topRight());
        const QColor green("#55db98"), yellow("#ffda70"), red("#ff6060");
        scale.setStops({{0, green}, {.64, green}, {.76, yellow}, {.88, yellow}, {.91, red}, {1, red}});
        fill = scale;
    }
    const bool aero = s.id == Theme::Aero;
    const auto empty = aero && r.height() > 15 ? QColor("#7097ae") : c.meterEmpty;
    QLinearGradient glass(r.topLeft(), r.bottomLeft());
    if (aero) {
        glass.setColorAt(0, QColor(255, 255, 255, 90));
        glass.setColorAt(.48, QColor(255, 255, 255, 12));
        glass.setColorAt(.51, QColor(0, 53, 96, 38));
        glass.setColorAt(1, Qt::transparent);
    }
    p.save();
    p.setPen(Qt::NoPen);
    if (continuous) {
        p.fillRect(r, empty);
        p.fillRect(QRectF(r.left(), r.top(), r.width() * fraction, r.height()), fill);
        if (aero) p.fillRect(r, glass);
    } else {
        const int count = qMax(6, qRound(r.width() / (r.height() > 15 ? 6 : 7.6)));
        const auto step = r.width() / count;
        for (int i = 0; i < count; ++i) {
            p.setBrush(i + .5 < count * fraction ? fill : QBrush(empty));
            const QRectF segment(r.x() + i * step, r.top(), qMax(1., step - 1.8), r.height());
            if (s.id == Theme::Synthesizer) {
                for (int j = 0; j < 3; ++j)
                    p.drawRect(
                        QRectF(segment.x(), r.y() + j * r.height() / 3, segment.width(), r.height() / 3 - 1));
            } else if (s.id == Theme::NorthernLights) {
                p.drawRoundedRect(segment, 2.4, 2.4);
            } else if (aero) {
                p.drawRect(segment);
                p.fillRect(segment, glass);
            } else
                p.drawRect(segment);
        }
    }
    p.restore();
}

void paintCheck(QPainter &p, QPointF center) {
    const auto &s = currentStyle();
    const QColor fill = s.developer() ? s.selection : s.hotInk;
    p.save();
    p.setBrush(fill);
    p.setPen(QPen(s.page, s.developer() ? 2 : 1));
    const QRect box(qRound(center.x()) - 10, qRound(center.y()) - 10, 20, 20);
    if (s.radius())
        p.drawEllipse(box);
    else
        p.drawRect(box);
    glyph(Glyph::Check, contrastInk(fill), 16).paint(&p, box.adjusted(2, 2, -2, -2));
    p.restore();
}

void paintLayout(QPainter &p, const QRectF &area, bool dock) {
    const auto &s = currentStyle();
    const auto &c = s.colors;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal scale = qMin(area.width() / 170., area.height() / 96.);
    p.translate(area.center());
    p.scale(scale, scale);
    p.translate(-85, -48);
    const QRectF window = dock ? QRectF(12, 24, 146, 49) : QRectF(49, 5, 72, 86);
    const auto fill = s.developer() ? QBrush(s.selection) : ramp(window, c.filteredMeter);
    const auto bar = [&](double x, double y, double w, double h, const QBrush &b) {
        p.setPen(Qt::NoPen);
        p.setBrush(b);
        p.drawRoundedRect(QRectF(x, y, w, h), s.radius(1), s.radius(1));
    };
    p.setPen(QPen(c.muted, s.developer() ? 2 : 1));
    p.setBrush(s.page);
    p.drawRoundedRect(window, s.radius(5), s.radius(5));
    const auto x = window.x() + 7, y = window.y() + 6;
    bar(x, y, 6, 4, fill);
    bar(x + 9, y + 1, 16, 2, c.muted);
    bar(x + 28, y + 1, 3, 2, s.good());
    if (dock) {
        bar(58, 31, 36, 2, s.softLine);
        bar(58, 31, 26, 2, fill);
        bar(123, 30, 27, 6, fill);
        bar(18, 41, 133, 1, s.softLine);
        paintMark(p, QRectF(69, 47, 32, 18), s);
        for (int a : {19, 113}) {
            bar(a, 49, 38, 3, c.muted);
            for (int j = 0; j < 10; ++j)
                bar(a + 4 * j, 59, 2.8, 2, a == 19 ? c.muted : s.hotInk);
        }
    } else {
        p.setPen(QPen(s.softLine, 3.5, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(66, 21, 38, 38), 226 * 16, -272 * 16);
        p.setPen(QPen(fill, 3.5, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(66, 21, 38, 38), 226 * 16, -231 * 16);
        QFont f = p.font();
        f.setPixelSize(10);
        f.setBold(true);
        p.setFont(f);
        p.setPen(c.ink);
        p.drawText(QRectF(64, 26, 42, 28), Qt::AlignCenter, "85%");
        for (int j = 0; j < 14; ++j) {
            bar(57 + j * 4, 64, 2.7, 2, c.muted);
            if (j < 11) bar(57 + j * 4, 69, 2.7, 2, s.hotInk);
        }
        bar(56, 77, 58, 7, fill);
    }
    p.restore();
}
} // namespace vocum

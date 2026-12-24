#include "instruments.hpp"
#include "art.hpp"

#include <QCache>
#include <QPainterPath>
#include <QtMath>
#include <cmath>

namespace vocum {
namespace {

QColor alpha(QColor color, int opacity) {
    color.setAlpha(opacity);
    return color;
}

void glow(QPainter &p, QPointF center, qreal radius, QColor light) {
    QRadialGradient gradient(center, radius);
    gradient.setColorAt(0, light);
    gradient.setColorAt(1, alpha(light, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(gradient);
    p.drawEllipse(center, radius, radius);
}

// Only the UI thread calls these painters. Cache the static artwork, never a
// level, a widget or a suppression value. Include the Orbit transform as well
// as the display scale so the fine machining stays sharp after a screen move.
QCache<QString, QImage> &layers() {
    static QCache<QString, QImage> cache(12 * 1024); // KiB across all displays, themes and layouts
    return cache;
}

template <class Draw>
void artwork(QPainter &p, const QRectF &rect, Theme theme, const char *part, Draw draw) {
    auto &cache = layers();
    const auto scale = p.deviceTransform();
    const int w = qBound(1, qCeil(rect.width() * qAbs(scale.m11())), 2400);
    const int h = qBound(1, qCeil(rect.height() * qAbs(scale.m22())), 1200);
    const auto key = QString("%1/%2/%3/%4/%5/%6/%7")
                         .arg(part).arg(int(theme)).arg(w).arg(h)
                         .arg(rect.width()).arg(rect.height()).arg(p.device()->devicePixelRatioF());
    auto *image = cache.object(key);
    if (!image) {
        image = new QImage(w, h, QImage::Format_ARGB32_Premultiplied);
        if (image->isNull()) {
            delete image;
            return;
        }
        image->fill(Qt::transparent);
        QPainter layer(image);
        layer.setRenderHint(QPainter::Antialiasing);
        layer.scale(w / rect.width(), h / rect.height());
        layer.translate(-rect.topLeft());
        draw(layer);
        layer.end();
        if (!cache.insert(key, image, qCeil(image->sizeInBytes() / 1024.))) return;
    }
    p.drawImage(rect, *image);
}

struct Grain {
    quint32 seed;
    qreal next() {
        seed = seed * 1664525u + 1013904223u;
        return seed / 4294967296.;
    }
};

void sky(QPainter &p, const QRectF &r, const ThemeSpec &s, bool orbit) {
    Grain sample{324};
    QLinearGradient sky(r.topLeft(), r.bottomRight());
    sky.setStops({{0, s.page}, {.52, QColor("#17193c")}, {1, s.page}});
    p.fillRect(r, sky);
    const auto gold = s.colors.brand.front();
    const QColor clouds[] = {QColor("#9a5ecc"), QColor("#4161e9"), QColor("#ffbf66")};
    for (int i = 0; i < 82; ++i) {
        const qreal x = sample.next() - .5;
        const qreal y = -.63 * x + (sample.next() - .5) * .37;
        const auto radius = (.08 + .29 * sample.next()) * r.height();
        glow(p, {x * r.width(), y * r.height()}, radius, alpha(clouds[i % 3], i % 3 == 2 ? 14 : 24));
    }
    for (int i = 0; i < (orbit ? 225 : 70); ++i) {
        const QPointF star(r.left() + r.width() * sample.next(), r.top() + r.height() * sample.next());
        const auto brightness = std::pow(sample.next(), 5);
        const auto size = .35 + brightness * 1.12;
        p.setPen(Qt::NoPen);
        p.setBrush(alpha(s.colors.ink, 111 + int(120 * brightness)));
        p.drawEllipse(star, size, size);
        if (brightness > .89) {
            p.setPen(QPen(alpha(gold, 203), .8));
            p.drawLine(star - QPointF(4, 0), star + QPointF(4, 0));
            p.drawLine(star - QPointF(0, 4), star + QPointF(0, 4));
        }
    }
    for (auto sign : {-1, 1}) {
        const auto x = r.width() * .5 * sign;
        const auto y = sign * r.height() * -.18;
        const QPolygonF stars{{x * .54, y * 1.48}, {x * .69, y * 1.96}, {x * .82, y * .55},
                              {x * .88, y * 1.48}, {x * .98, y * 1.09}};
        p.setPen(QPen(alpha(gold, 115), .85));
        p.drawPolyline(stars);
        p.setBrush(gold);
        for (const auto point : stars) p.drawEllipse(point, 1.05, 1.05);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(alpha(gold, 99), .8));
    for (int j = 0; j < 9; ++j) {
        p.save();
        p.rotate(17. + 24.5 * j);
        const auto a = (orbit ? 137. : 69.) * (1 + .061 * j);
        p.drawEllipse(QPointF(), a, .55 * a);
        p.restore();
    }
}

void circuit(QPainter &p, const QRectF &r, const ThemeSpec &s, bool orbit) {
    Grain sample{326};
    const auto violet = s.colors.brand.front(), cyan = s.colors.brand.back();
    glow(p, {}, orbit ? 225 : 119, alpha(violet, 83));
    p.setBrush(Qt::NoBrush);
    for (int j = 0; j < (orbit ? 14 : 10); ++j) {
        const qreal radius = orbit ? 126 + j * 8 : 57 + j * 8;
        const QRectF ring(-radius, -radius, 2 * radius, 2 * radius);
        p.setPen(QPen(alpha(violet, 53), .9));
        p.drawEllipse(ring);
        p.setPen(QPen(alpha(cyan, 88), .7 + 1.9 * sample.next()));
        const int start = int(5760 * sample.next());
        p.drawArc(ring, start, int(1620 * sample.next()));
    }
    const auto start = orbit ? 113. : 51.;
    const auto bend = qBound(7., (r.width() * .485 - start) * .46, orbit ? 30. : 26.);
    for (auto sign : {-1, 1}) {
        p.save();
        p.scale(sign, 1);
        for (int i = -4; i <= 4; ++i) {
            const qreal y = i * (orbit ? 9 : 6);
            const auto end = i == 0 ? y : y + std::copysign(bend, y);
            const QPointF terminal(start + 2 * bend, end);
            p.setPen(QPen(alpha(i % 2 ? violet : cyan, i % 3 ? 117 : 207), i % 3 ? 1 : 1.65));
            p.drawPolyline(QPolygonF{{start, y}, {start + bend, y}, terminal, {r.right(), end}});
            p.setBrush(cyan);
            p.setPen(Qt::NoPen);
            p.drawEllipse(terminal, 1.9, 1.9);
        }
        p.restore();
    }
    for (int j = 0; j < (orbit ? 77 : 21); ++j) {
        const QPointF center(r.left() + r.width() * sample.next(), r.top() + r.height() * sample.next());
        glow(p, center, sample.next() * 4.7 + 1.3, alpha(cyan, 175));
    }
}

void brushed(QPainter &p, const QRectF &r, const ThemeSpec &s) {
    QLinearGradient base(r.topLeft(), r.bottomLeft());
    base.setStops({{0, s.page}, {.42, QColor("#565551")}, {.62, QColor("#4a4946")}, {1, s.page}});
    p.fillRect(r, base);
    Grain grain{331};
    for (int j = 0; j < 1100; ++j) {
        const auto x = r.left() + grain.next() * r.width();
        const auto y = r.top() + grain.next() * r.height();
        const auto length = qMin(r.right() - x, grain.next() * 210.);
        p.fillRect(QRectF(x, y, length, .58), j % 2 ? QColor(255, 255, 255, 12) : QColor(0, 0, 0, 18));
    }
    for (int i = -int(r.width() / 44); i <= int(r.width() / 44); ++i) {
        const qreal x = i * 22;
        p.fillRect(QRectF(x, -32, 1, 64), alpha(s.colors.ink, 48));
        p.fillRect(QRectF(x, -6, 1.5, 12), alpha(s.hotInk, 94));
    }
    for (int side : {-1, 1})
        for (int end : {-1, 1}) {
            const bool wide = r.width() > 3 * r.height();
            QPointF center((r.right() - (wide ? 10 : 16)) * side, (r.bottom() - (wide ? 14 : 22)) * end);
            p.setPen(QPen(QColor(255, 255, 255, 70), .95));
            p.setBrush(QColor(20, 20, 20, 202));
            p.drawEllipse(center, 4.2, 4.2);
            p.setPen(QPen(QColor(255, 255, 255, 99), 1.1));
            p.drawLine(center - QPointF(1.8, 1.8), center + QPointF(1.8, 1.8));
        }
}

void channels(QPainter &p, const QRectF &r) {
    // These are recessed, unlit channels. Only paintMeter draws actual readings.
    const qreal h = r.height() * .41;
    for (qreal left = -26 * qCeil(r.right() / 26) - 11; left <= r.right(); left += 26) {
        p.fillRect(QRectF(left, -h, 23, 2 * h), QColor("#09111b"));
        p.fillRect(QRectF(left + 22, -h, .9, 2 * h), QColor("#334353"));
        for (qreal y = -h + 8; y < h - 8; y += 8)
            p.fillRect(QRectF(left + 4, y, 15, 5), QColor("#243442"));
    }
}

void traces(QPainter &p, const QRectF &r, const ThemeSpec &s) {
    p.setBrush(Qt::NoBrush);
    for (int i = -3; i < 4; ++i) {
        QPainterPath path;
        for (qreal x = r.left(); x <= r.right() + 2; x += 2) {
            const qreal y = (8 * std::sin(x * .043 + i * .19) * std::cos(x * .025 - i * .1)) + i * 2.1;
            if (x == r.left()) path.moveTo(x, y);
            else path.lineTo(x, y);
        }
        p.setPen(QPen(alpha(s.colors.brand[i <= 0 ? 0 : 2], 119), .86));
        p.drawPath(path);
    }
}

void field(QPainter &p, const QRectF &area, const ThemeSpec &s, bool orbit) {
    p.save();
    p.translate(area.center());
    const auto unit = area.height() / (orbit ? 232. : area.width() > area.height() * 3 ? 158. : 118.);
    p.scale(unit, unit);
    const auto size = area.size() / unit;
    const QRectF r(-size.width() * .5, -size.height() * .5, size.width(), size.height());
    switch (s.id) {
    case Theme::Celestial: sky(p, r, s, orbit); break;
    case Theme::Singularity: circuit(p, r, s, orbit); break;
    case Theme::Reference: brushed(p, r, s); break;
    case Theme::Mastering: channels(p, r); break;
    default: break;
    }
    if (s.id != Theme::Mastering) traces(p, r, s);
    if (!orbit) {
        glow(p, {}, 56, alpha(s.colors.brand.front(), 96));
        glow(p, {}, 44, alpha(s.page, 189));
    }
    p.restore();
    p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    QLinearGradient fade(area.topLeft(), area.bottomLeft());
    fade.setStops({{0, Qt::transparent}, {.16, Qt::black}, {.80, Qt::black}, {1, Qt::transparent}});
    p.fillRect(area, fade);
    if (!orbit && area.width() < area.height() * 3) {
        QLinearGradient edge(area.topLeft(), area.topRight());
        edge.setStops({{0, Qt::transparent}, {.14, Qt::black}, {.86, Qt::black}, {1, Qt::transparent}});
        p.fillRect(area, edge);
    }
}

void bezel(QPainter &p, const ThemeSpec &s) {
    const auto &c = s.colors;
    p.setPen(Qt::NoPen);
    glow(p, {}, 136, QColor(0, 0, 0, 120));
    p.setBrush(alpha(s.page, 236));
    p.drawEllipse(QPointF(), 122, 122);
    const bool reference = s.id == Theme::Reference;
    const bool metal = reference || s.id == Theme::Mastering;
    const auto radius = metal ? 81.3 : 90.;
    if (metal) {
        QConicalGradient steel(0, 0, 0);
        steel.setStops({{0, QColor("#707478")}, {1./6, QColor("#fffdf1")}, {2./6, QColor("#545559")},
                        {.5, QColor("#d4d8e0")}, {4./6, QColor("#6b7075")}, {5./6, QColor("#f9f2de")},
                        {1, QColor("#707478")}});
        p.setBrush(steel);
        p.drawEllipse(QPointF(), 90.5, 90.5);
        p.setPen(QPen(QColor(24, 29, 36, 147), 1.13, Qt::SolidLine, Qt::FlatCap));
        for (int i = 0; i < 180; ++i) {
            const auto a = qDegreesToRadians(2. * i);
            const QPointF direction(std::sin(a), std::cos(a));
            p.drawLine(direction * 81.5, direction * 90.4);
        }
        p.setPen(QPen(QColor(0, 0, 0, 176), .85));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(), 91, 91);
    }
    if (reference) {
        QConicalGradient satin(0, 0, 0);
        satin.setStops({{0, QColor("#333333")}, {1./6, QColor("#575652")}, {2./6, QColor("#252523")},
                        {.5, QColor("#424240")}, {4./6, QColor("#222222")}, {5./6, QColor("#565551")},
                        {1, QColor("#333333")}});
        p.setBrush(satin);
    } else {
        QLinearGradient face(-52, -81, 52, 81);
        face.setStops({{0, s.surface}, {.54, s.page}, {1, s.surface}});
        p.setBrush(face);
    }
    p.setPen(QPen(alpha(c.brand.front(), 153), 1.1));
    p.drawEllipse(QPointF(), radius, radius);
    if (s.id == Theme::Celestial) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(alpha(c.brand.front(), 156), .85));
        for (qreal inner : {78.75, 82.25, 87.45}) p.drawEllipse(QPointF(), inner, inner);
        p.setPen(Qt::NoPen);
        p.setBrush(c.brand.front());
        for (int i = 0; i < 12; ++i) {
            const auto a = qDegreesToRadians(i * 30.);
            p.drawEllipse(QPointF(74.5 * std::sin(a), 74.5 * std::cos(a)), 1.78, 1.78);
        }
    } else if (s.id == Theme::Singularity) {
        glow(p, {}, 87, alpha(c.brand.front(), 64));
        p.setPen(QPen(alpha(c.brand.back(), 120), .92));
        for (int j = 0; j < 3; ++j) {
            qreal r = 72. + j * 3.5;
            p.drawArc(QRectF(-r, -r, 2 * r, 2 * r), -j * 1833, -1558);
        }
    }
}

} // namespace

void paintInstrumentField(QPainter &p, const QRectF &area, const ThemeSpec &s, bool orbit, qreal level) {
    if (area.isEmpty()) return;
    // Use local coordinates in the cached layer, including in scrolled gallery tiles.
    p.save();
    p.translate(area.topLeft());
    const QRectF local(QPointF(), area.size());
    artwork(p, local, s.id, orbit ? "orbit" : "dock", [&](QPainter &layer) { field(layer, local, s, orbit); });
    if (level > 0) {
        const qreal unit = area.height() / (orbit ? 232. : 118.);
        const auto tint = alpha(s.colors.brand.front(), qRound(level * (orbit ? 61 : 94)));
        if (!orbit) {
            glow(p, local.center(), 55 * unit, tint);
        } else if (s.id != Theme::Mastering) {
            for (int side : {-1, 1}) {
                const auto offset = QPointF(side * qMin(area.width() * .39, 155. * unit), -side * 36. * unit);
                glow(p, local.center() + offset, 60 * unit, tint);
            }
        }
    }
    p.restore();
}

void paintInstrumentFace(QPainter &p, const ThemeSpec &s, bool focus, qreal level) {
    p.save();
    artwork(p, {-136, -136, 272, 272}, s.id, "bezel", [&](QPainter &layer) { bezel(layer, s); });
    if (s.id == Theme::Singularity && level > 0)
        glow(p, {}, 76, alpha(s.colors.brand.front(), qRound(level * 37)));
    if (focus) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(s.colors.focus, 2.2));
        p.drawEllipse(QPointF(), 92.8, 92.8);
    }
    p.restore();
}

void paintSegmentedArc(QPainter &p, const ThemeSpec &s, int value) {
    // One tick per whole percent on the native 272-degree sweep. Clipping the
    // filled path at the handle leaves the unlit segments fixed for all levels.
    static const QRectF track(-100, -100, 200, 200);
    static const auto segments = [] {
        QPainterPath path;
        for (int i = 0; i < 100; ++i) {
            const auto angle = 226. - i * 2.72 - .27;
            path.arcMoveTo(track, angle);
            path.arcTo(track, angle, -2.18);
        }
        return path;
    }();
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(s.colors.meterEmpty, 8.8, Qt::SolidLine, Qt::FlatCap));
    p.drawPath(segments);
    if (value > 0) {
        const auto wedge = track.adjusted(-10, -10, 10, 10);
        QPainterPath clip;
        clip.moveTo(track.center());
        clip.arcTo(wedge, 226, -2.72 * value);
        clip.closeSubpath();
        p.setClipPath(clip, Qt::IntersectClip);
        const auto ink = ramp(track, s.colors.brand);
        p.setPen(QPen(ink, 8.8, Qt::SolidLine, Qt::FlatCap));
        p.drawPath(segments);
    }
    p.restore();
}

} // namespace vocum

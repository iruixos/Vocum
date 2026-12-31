#pragma once

#include "theme.hpp"
#include <QIcon>
#include <QPainter>

namespace vocum {

enum class Glyph {
    Mic,
    Muted,
    Listen,
    Echo,
    Output,
    Waveform,
    Power,
    Refresh,
    Play,
    Stop,
    Down,
    Up,
    Check,
    Tray,
    Gear,
    Info,
    Palette,
    Swatch,
    Update,
    Lock,
    Chip,
    Shield,
    Layers
};

QIcon glyph(Glyph id, const QColor &ink, int size = 20);
QBrush ramp(const QRectF &rect, const std::array<QColor, 3> &stops);
void paintMark(QPainter &p, const QRectF &area, const ThemeSpec &s);
void paintSound(QPainter &p, const QRectF &area, const ThemeSpec &s, bool orbit, qreal level = 0);
void paintGallery(QPainter &p, const QRectF &area, const ThemeSpec &s);
void paintMeter(QPainter &p, const QRectF &area, bool filtered, double fraction, bool continuous);
void paintCheck(QPainter &p, QPointF center);
void paintLayout(QPainter &p, const QRectF &area, bool dock);
void diamond(QPainter &p, QPointF center, qreal r);

} // namespace vocum

#pragma once

#include "theme.hpp"

class QRectF;

namespace vocum {

void paintInstrumentField(QPainter &, const QRectF &, const ThemeSpec &, bool orbit, qreal level);
void paintInstrumentFace(QPainter &, const ThemeSpec &, bool focus, qreal level);
void paintSegmentedArc(QPainter &, const ThemeSpec &, int value);

} // namespace vocum

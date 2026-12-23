#pragma once

#include <QDialog>

namespace vocum {

// An alpha surface has to be requested before the window is shown. Whether
// the desktop supports blur is a separate, per-window decision.
void prepareAero(QWidget &window);
bool aeroBlur(const QWidget &widget);

class AeroDialog : public QDialog {
  public:
    explicit AeroDialog(QWidget *parent);

  protected:
    void paintEvent(QPaintEvent *event) override;
    QWidget *glassSidebar_ = nullptr;
};

void paintAeroFrame(QPainter &p, const QRect &bounds, bool blur, int header, int footer);
void paintAeroSky(QPainter &p, const QRectF &bounds);
void paintAeroLens(QPainter &p, bool focus);
void paintAeroButton(QPainter &p, const QRectF &bounds, bool hovered, bool focused, bool selected);

} // namespace vocum

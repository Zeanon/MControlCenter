#ifndef FANCURVEWIDGET_H
#define FANCURVEWIDGET_H

#include <QList>
#include <QWidget>

class QPainter;
class QPainterPath;
class QSlider;
class QSpinBox;

// Draws a fan curve and lets its points be dragged. It holds no values of its own:
// they stay in the given controls, so everything connected to those keeps working.
class FanCurveWidget : public QWidget {
    Q_OBJECT

public:
    // speeds has one control per step, temps the threshold between each step and the next.
    FanCurveWidget(const QList<QSlider *> &speeds, const QList<QSpinBox *> &temps, QWidget *parent = nullptr);

    [[nodiscard]] QSize minimumSizeHint() const override { return {420, 280}; }
    // Draws a smooth line through the points, on top of the steps the EC works in.
    void setSmooth(bool enabled);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    [[nodiscard]] QRectF plot() const;
    [[nodiscard]] double toX(double temp) const;
    [[nodiscard]] double toY(double speed) const;
    [[nodiscard]] QPointF handle(int step) const;
    void setThreshold(int step, int temp) const;
    [[nodiscard]] QPainterPath curvePath() const;
    void paintLabels(QPainter &painter, const QColor &color) const;

    const QList<QSlider *> speeds;
    const QList<QSpinBox *> temps;
    int selected = 0; // -1: no point
    int lowestUnderCursor = 0; // the first of the points lying on top of the selected one
    QPointF pressPos;
    QPointF grabOffset; // from the point to where it was grabbed
    bool moved = false; // past the jitter of a click
    bool movedSideways = false;
    bool dragging = false;
    bool smooth = false;
};

#endif // FANCURVEWIDGET_H

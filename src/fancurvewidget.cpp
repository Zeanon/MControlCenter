#include "fancurvewidget.h"
#include "helper/service.h"

#include <QKeyEvent>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QSpinBox>

#include <algorithm>

namespace {
    constexpr int maxTemp = 100;
    constexpr double handleRadius = 6;
    constexpr double grabDistance = 16;
    constexpr double dragThreshold = 4;
}

FanCurveWidget::FanCurveWidget(const QList<QSlider *> &speeds, const QList<QSpinBox *> &temps, QWidget *parent)
        : QWidget(parent), speeds(speeds), temps(temps) {
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setToolTip(tr("Drag a point: up and down sets the speed, sideways the temperature.\n"
                  "Keyboard: Page Up/Down selects a point, arrow keys move it, Esc deselects."));
    for (const QSlider *slider: speeds)
        connect(slider, &QSlider::valueChanged, this, qOverload<>(&QWidget::update));
    for (const QSpinBox *spinBox: temps)
        connect(spinBox, &QSpinBox::valueChanged, this, qOverload<>(&QWidget::update));
}

QRectF FanCurveWidget::plot() const {
    return QRectF(rect()).adjusted(46, 18, -14, -26);
}

double FanCurveWidget::toX(const double temp) const {
    return plot().left() + plot().width() * temp / maxTemp;
}

double FanCurveWidget::toY(const double speed) const {
    return plot().bottom() - plot().height() * speed / fanMaxSpeed;
}

// The point where a step begins. The first step applies from the start, so its point sits at 0 °C.
QPointF FanCurveWidget::handle(const int step) const {
    const int temp = step == 0 ? 0 : temps.at(step - 1)->value();
    return {toX(qMin(temp, maxTemp)), toY(speeds.at(step)->value())};
}

// Keeps the thresholds in ascending order, as the helper accepts no other.
void FanCurveWidget::setThreshold(const int step, const int temp) const {
    const int index = step - 1;
    const int lower = index > 0 ? temps.at(index - 1)->value() : 0;
    const int upper = index + 1 < temps.size() ? temps.at(index + 1)->value() : temps.at(index)->maximum();
    // An already unordered curve must stay movable, to be able to repair it.
    temps.at(index)->setValue(lower <= upper ? qBound(lower, temp, upper) : temp);
}

void FanCurveWidget::setSmooth(const bool enabled) {
    smooth = enabled;
    update();
}

// Level at the first speed up to the first threshold, then a smooth line through the points.
// Monotone cubic interpolation, so that it never swings beyond the two points it connects.
QPainterPath FanCurveWidget::curvePath() const {
    QList<QPointF> points;
    for (int step = 0; step < speeds.size(); ++step)
        points << handle(step);

    // Points above each other are connected by a straight line, which needs no slope.
    QList<double> slopes(points.size(), 0.0);
    for (int i = 2; i + 1 < points.size(); ++i) {
        const double before = points.at(i).x() - points.at(i - 1).x();
        const double after = points.at(i + 1).x() - points.at(i).x();
        if (before <= 0 || after <= 0)
            continue;
        const double rise = (points.at(i).y() - points.at(i - 1).y()) / before;
        const double nextRise = (points.at(i + 1).y() - points.at(i).y()) / after;
        if (rise * nextRise > 0) // else a peak or a flat part, which stays level
            slopes[i] = 3 * (before + after) /
                        ((2 * after + before) / rise + (after + 2 * before) / nextRise);
    }

    QPainterPath path(points.first());
    path.lineTo(points.at(1).x(), points.first().y());
    path.lineTo(points.at(1));
    for (int i = 2; i < points.size(); ++i) {
        const QPointF from = points.at(i - 1);
        const QPointF to = points.at(i);
        const double third = (to.x() - from.x()) / 3;
        if (third <= 0)
            path.lineTo(to);
        else
            path.cubicTo(from + QPointF(third, slopes.at(i - 1) * third),
                         to - QPointF(third, slopes.at(i) * third), to);
    }
    path.lineTo(plot().right(), points.last().y());
    return path;
}

void FanCurveWidget::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF area = plot();
    const QColor text = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::Text);
    const auto faded = [&text](const int alpha) {
        QColor color = text;
        color.setAlpha(alpha);
        return color;
    };
    const QColor grid = faded(60);
    const QColor curve = isEnabled() ? palette().color(QPalette::Highlight) : faded(160);

    painter.fillRect(area, palette().color(QPalette::Base));
    // Speeds the helper refuses at high temperatures
    painter.fillRect(QRectF(QPointF(toX(fanGuardTemp), toY(fanGuardMinSpeed)), area.bottomRight()),
                     QColor(220, 60, 60, isEnabled() ? 45 : 20));

    for (int speed = 0; speed <= fanMaxSpeed; speed += 25) {
        painter.setPen(QPen(grid, 0, Qt::DotLine));
        painter.drawLine(QPointF(area.left(), toY(speed)), QPointF(area.right(), toY(speed)));
        painter.setPen(text);
        painter.drawText(QRectF(0, toY(speed) - 8, area.left() - 6, 16), Qt::AlignRight | Qt::AlignVCenter,
                         QString("%1%").arg(speed));
    }
    for (int temp = 0; temp <= maxTemp; temp += 10) {
        painter.setPen(QPen(grid, 0, Qt::DotLine));
        painter.drawLine(QPointF(toX(temp), area.top()), QPointF(toX(temp), area.bottom()));
        painter.setPen(text);
        painter.drawText(QRectF(toX(temp) - 25, area.bottom() + 6, 50, 16), Qt::AlignCenter,
                         temp == maxTemp ? QString("°C") : QString::number(temp));
    }

    // The EC works in steps: each speed holds up to the next threshold.
    QPolygonF steps;
    double from = area.left();
    for (int step = 0; step < speeds.size(); ++step) {
        const double to = step < temps.size() ? toX(qMin(temps.at(step)->value(), maxTemp)) : area.right();
        const double y = toY(speeds.at(step)->value());
        steps << QPointF(from, y) << QPointF(to, y);
        from = to;
    }
    painter.setPen(smooth ? QPen(faded(90), 1) : QPen(curve, 2));
    painter.drawPolyline(steps);
    if (smooth) {
        painter.setPen(QPen(curve, 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(curvePath());
    }

    for (int step = 0; step < speeds.size(); ++step) {
        const bool active = isEnabled() && hasFocus() && step == selected;
        painter.setPen(QPen(curve, 2));
        painter.setBrush(active ? curve : palette().color(QPalette::Base));
        painter.drawEllipse(handle(step), handleRadius, handleRadius);
    }
    // With no point selected, only this shows that the keys go to the curve.
    if (hasFocus() && selected < 0) {
        painter.setPen(QPen(curve, 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(area);
    }
    paintLabels(painter, text);
}

// Writes each point's speed above it, or below if that is taken. A label with no free place is
// left out, the input boxes show every value. The selected point is labelled first and always.
void FanCurveWidget::paintLabels(QPainter &painter, const QColor &color) const {
    const QRectF area = plot();
    QList<int> order;
    for (int step = 0; step < speeds.size(); ++step) {
        if (step == selected && isEnabled() && hasFocus())
            order.prepend(step);
        else
            order.append(step);
    }

    painter.setPen(color);
    QList<QRectF> taken; // the circles first, no label may cover a point
    for (int step = 0; step < speeds.size(); ++step) {
        const double reach = handleRadius + 1; // with the outline
        taken << QRectF(handle(step) - QPointF(reach, reach), QSizeF(2 * reach, 2 * reach));
    }
    for (const int step: order) {
        const QPointF point = handle(step);
        const bool active = isEnabled() && hasFocus() && step == selected;
        QString label = QString("%1%").arg(speeds.at(step)->value());
        if (active && step > 0)
            label = QString("%1 °C · %2").arg(temps.at(step - 1)->value()).arg(label);

        const double width = painter.fontMetrics().horizontalAdvance(label) + 2;
        const double left = qBound(area.left(), point.x() - width / 2, area.right() - width);
        bool placed = false;
        for (const double top: {point.y() - 24, point.y() + 8}) {
            const QRectF place(left, top, width, 16);
            const bool inside = place.top() >= area.top() - 16 && place.bottom() <= area.bottom();
            const bool free = std::none_of(taken.cbegin(), taken.cend(),
                                           [&place](const QRectF &other) { return other.intersects(place); });
            if (inside && free) {
                painter.drawText(place, Qt::AlignCenter, label);
                taken << place;
                placed = true;
                break;
            }
        }
        // The readout while dragging must not get lost, even if it has to cover something.
        if (!placed && active) {
            const QRectF place(left, qMax(point.y() - 24, area.top() - 16), width, 16);
            painter.drawText(place, Qt::AlignCenter, label);
            taken << place;
        }
    }
}

void FanCurveWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton)
        return;
    dragging = false; // the release of an earlier drag may never have arrived
    double nearest = grabDistance;
    int found = -1;
    for (int step = 0; step < speeds.size(); ++step) {
        const double distance = QLineF(handle(step), event->position()).length();
        if (distance <= nearest) {
            nearest = distance;
            found = step;
        }
    }
    if (found < 0) { // a click beside the points deselects
        selected = -1;
        update();
        return;
    }
    selected = found;
    lowestUnderCursor = found;
    while (lowestUnderCursor > 0 && QLineF(handle(lowestUnderCursor - 1), handle(found)).length() < 1)
        --lowestUnderCursor;
    pressPos = event->position();
    grabOffset = pressPos - handle(found);
    moved = false;
    movedSideways = false;
    dragging = true;
    update();
}

void FanCurveWidget::mouseMoveEvent(QMouseEvent *event) {
    if (!dragging)
        return;
    const QPointF distance = event->position() - pressPos;
    if (!moved) {
        if (distance.manhattanLength() < dragThreshold)
            return;
        moved = true;
        // Of points lying on each other, a start to the left takes the one that can go there.
        if (-distance.x() > qAbs(distance.y()))
            selected = lowestUnderCursor;
    }
    // A change of speed alone must not shift the temperature along with it.
    movedSideways = movedSideways || qAbs(distance.x()) > dragThreshold;

    const QRectF area = plot();
    const QPointF target = event->position() - grabOffset;
    speeds.at(selected)->setValue(qRound((area.bottom() - target.y()) / area.height() * fanMaxSpeed));
    if (selected > 0 && movedSideways)
        setThreshold(selected, qRound((target.x() - area.left()) / area.width() * maxTemp));
}

void FanCurveWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton)
        dragging = false;
}

void FanCurveWidget::keyPressEvent(QKeyEvent *event) {
    const bool pageKey = event->key() == Qt::Key_PageUp || event->key() == Qt::Key_PageDown;
    if (selected < 0 && !pageKey) { // nothing to move or deselect
        QWidget::keyPressEvent(event);
        return;
    }
    switch (event->key()) {
        case Qt::Key_Escape:
            selected = -1;
            dragging = false;
            break;
        case Qt::Key_Up:
        case Qt::Key_Down:
            speeds.at(selected)->setValue(speeds.at(selected)->value() + (event->key() == Qt::Key_Up ? 1 : -1));
            break;
        case Qt::Key_Left:
        case Qt::Key_Right:
            if (selected > 0)
                setThreshold(selected, temps.at(selected - 1)->value() + (event->key() == Qt::Key_Right ? 1 : -1));
            break;
        case Qt::Key_PageUp:
            selected = qMin(selected + 1, static_cast<int>(speeds.size()) - 1);
            break;
        case Qt::Key_PageDown:
            selected = qMax(selected - 1, 0);
            break;
        default:
            QWidget::keyPressEvent(event);
            return;
    }
    update();
}

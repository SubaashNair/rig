#include "historygraph.h"

#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QQmlEngine>

#include <cmath>

void registerQmlTypes() { qmlRegisterType<HistoryGraph>("Rig", 1, 0, "HistoryGraph"); }

HistoryGraph::HistoryGraph(QQuickItem *parent) : QQuickPaintedItem(parent) { setAntialiasing(true); }

void HistoryGraph::setSource(SensorModel *source) {
    if (m_source == source)
        return;
    if (m_source)
        disconnect(m_source, nullptr, this, nullptr);
    m_source = source;
    if (m_source)
        connect(m_source, &SensorModel::sampled, this, &HistoryGraph::refresh);
    emit sourceChanged();
    refresh();
}

void HistoryGraph::setKey(const QString &key) {
    if (m_key == key)
        return;
    m_key = key;
    emit keyChanged();
    refresh();
}

void HistoryGraph::setSpan(int seconds) {
    seconds = qMax(10, seconds);
    if (m_span == seconds)
        return;
    m_span = seconds;
    emit spanChanged();
    refresh();
}

void HistoryGraph::setUnit(const QString &unit) {
    if (m_unit == unit)
        return;
    m_unit = unit;
    emit unitChanged();
    update();
}

void HistoryGraph::setColor(QColor &member, const QColor &c) {
    if (member == c)
        return;
    member = c;
    emit colorsChanged();
    update();
}

QList<QPointF> HistoryGraph::visible() const {
    QList<QPointF> points;
    const QList<QPointF> *history = m_source ? m_source->history(m_key) : nullptr;
    if (!history || history->isEmpty())
        return points;
    const double start = double(m_source->latest() - qint64(m_span) * 1000);
    for (qsizetype i = 0; i < history->size(); ++i) {
        if (history->at(i).x() >= start) {
            if (i > 0 && points.isEmpty())
                points << history->at(i - 1);
            points << history->at(i);
        }
    }
    return points;
}

void HistoryGraph::refresh() {
    const QList<QPointF> points = visible();
    const double start = m_source ? double(m_source->latest() - qint64(m_span) * 1000) : 0;
    bool hasData = false;
    double lowest = 0, highest = 0;
    for (const QPointF &p : points) {
        // The point that leads in from the left counts only for the line.
        if (p.x() < start)
            continue;
        lowest = hasData ? qMin(lowest, p.y()) : p.y();
        highest = hasData ? qMax(highest, p.y()) : p.y();
        hasData = true;
    }
    const double current = hasData ? points.last().y() : 0;
    if (hasData != m_hasData || current != m_current || lowest != m_lowest || highest != m_highest) {
        m_hasData = hasData;
        m_current = current;
        m_lowest = lowest;
        m_highest = highest;
        emit statsChanged();
    }
    update();
}

void HistoryGraph::paint(QPainter *painter) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QList<QPointF> points = visible();
    if (!m_source || points.isEmpty())
        return;

    double lo = m_lowest, hi = m_highest;
    for (const QPointF &p : points) {
        lo = qMin(lo, p.y());
        hi = qMax(hi, p.y());
    }
    const QLocale locale;
    const bool degrees = m_unit == "°C";
    double step;
    int decimals;
    if (degrees) {
        // Whole steps around what's in view, at least 10 degrees tall, so a
        // steady reading doesn't look like a storm.
        step = hi - lo <= 15 ? 5 : hi - lo <= 40 ? 10 : 20;
        lo = std::floor((lo - 1) / step) * step;
        hi = std::ceil((hi + 1) / step) * step;
        if (hi - lo < 2 * step)
            hi = lo + 2 * step;
    } else {
        // A rate starts at nothing; the top is a round 1, 2 or 5 above the
        // busiest moment, and a quiet line stays near the floor of 10 KB/s.
        lo = 0;
        const double top = qMax(hi, 0.01);
        const double magnitude = std::pow(10.0, std::floor(std::log10(top)));
        step = top / magnitude <= 2 ? magnitude / 2 : top / magnitude <= 5 ? magnitude : magnitude * 2;
        hi = std::ceil(top / step) * step;
    }
    // One unit down the whole scale: KB/s while the top is under 1 MB/s.
    const bool kilobytes = !degrees && hi < 0.9995;
    const double shownStep = kilobytes ? step * 1000 : step;
    decimals = degrees ? 0 : shownStep < 0.995 ? (shownStep < 0.095 ? 2 : 1) : 0;
    auto label = [&](double v) {
        if (degrees)
            return locale.toString(v, 'f', 0) + "°";
        return locale.toString(kilobytes ? v * 1000 : v, 'f', decimals) + (kilobytes ? " KB/s" : " MB/s");
    };

    // Room on the left for the scale's labels. Time runs left to right in
    // every language, as on a clock's chart, so this isn't mirrored.
    QFont font = QGuiApplication::font();
    font.setPixelSize(11);
    painter->setFont(font);
    const QFontMetricsF metrics(font);
    const double labelWidth = metrics.horizontalAdvance(label(hi)) + 8;
    const QRectF plot(labelWidth, metrics.height() / 2, width() - labelWidth - 2, height() - metrics.height());
    if (plot.width() <= 10 || plot.height() <= 10)
        return;

    const double end = double(m_source->latest());
    const double start = end - double(m_span) * 1000;
    auto at = [&](const QPointF &p) {
        const double x = plot.left() + (p.x() - start) / (end - start) * plot.width();
        const double y = plot.bottom() - (p.y() - lo) / (hi - lo) * plot.height();
        return QPointF(qMax(plot.left(), x), y);
    };

    // The grid, with the temperature at each line.
    painter->setPen(QPen(m_gridColor, 1));
    for (double v = lo; v <= hi + 0.01; v += step) {
        const double y = plot.bottom() - (v - lo) / (hi - lo) * plot.height();
        painter->setPen(QPen(m_gridColor, 1));
        painter->drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        painter->setPen(m_textColor);
        painter->drawText(QRectF(0, y - metrics.height() / 2, labelWidth - 6, metrics.height()),
                          Qt::AlignRight | Qt::AlignVCenter, label(v));
    }
    if (degrees && hi >= hot && lo < hot) {
        const double y = plot.bottom() - (hot - lo) / (hi - lo) * plot.height();
        painter->setPen(QPen(m_hotColor, 1, Qt::DashLine));
        painter->drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }

    // The line in runs, broken where the readings stopped for a while, each
    // run with a soft fill beneath it.
    QList<QList<QPointF>> runs;
    for (qsizetype i = 0; i < points.size(); ++i) {
        if (runs.isEmpty() || points[i].x() - points[i - 1].x() > gap)
            runs.append(QList<QPointF>());
        runs.last() << at(points[i]);
    }
    painter->save();
    painter->setClipRect(plot);
    QColor fill = m_lineColor;
    for (const QList<QPointF> &run : runs) {
        QPainterPath line;
        line.moveTo(run.first());
        for (qsizetype i = 1; i < run.size(); ++i)
            line.lineTo(run[i]);
        if (run.size() > 1) {
            QPainterPath area = line;
            area.lineTo(run.last().x(), plot.bottom());
            area.lineTo(run.first().x(), plot.bottom());
            area.closeSubpath();
            QLinearGradient gradient(0, plot.top(), 0, plot.bottom());
            fill.setAlphaF(0.30);
            gradient.setColorAt(0, fill);
            fill.setAlphaF(0.02);
            gradient.setColorAt(1, fill);
            painter->fillPath(area, gradient);
        }
        painter->setPen(QPen(m_lineColor, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(line);
    }
    // The latest reading as a dot at the right edge.
    painter->setPen(Qt::NoPen);
    painter->setBrush(m_lineColor);
    painter->drawEllipse(at(points.last()), 3, 3);
    painter->restore();
}

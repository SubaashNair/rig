#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>

#include "sensormodel.h"

// A line graph of one sensor's readings over the last `span` seconds, read
// straight from the model's history rather than handed over as a list, and
// redrawn after every sample. The right edge is the latest sample, so a
// paused window holds still; a gap in the readings is a gap in the line.
class HistoryGraph : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(SensorModel *source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QString key READ key WRITE setKey NOTIFY keyChanged)
    Q_PROPERTY(int span READ span WRITE setSpan NOTIFY spanChanged)
    // °C scales around the readings with a warning line; anything else, such
    // as MB/s, scales up from zero.
    Q_PROPERTY(QString unit READ unit WRITE setUnit NOTIFY unitChanged)
    Q_PROPERTY(QColor lineColor MEMBER m_lineColor WRITE setLineColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor hotColor MEMBER m_hotColor WRITE setHotColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor gridColor MEMBER m_gridColor WRITE setGridColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor textColor MEMBER m_textColor WRITE setTextColor NOTIFY colorsChanged)
    // Drawn as columns of square cells, without scale or grid, for a graph
    // that sits behind something else and is read at a glance.
    Q_PROPERTY(bool pixelated READ pixelated WRITE setPixelated NOTIFY styleChanged)
    // The side of one cell, gap included, in pixels.
    Q_PROPERTY(int cell READ cell WRITE setCell NOTIFY styleChanged)
    // What the visible stretch of the line holds.
    Q_PROPERTY(bool hasData READ hasData NOTIFY statsChanged)
    Q_PROPERTY(double current READ current NOTIFY statsChanged)
    Q_PROPERTY(double lowest READ lowest NOTIFY statsChanged)
    Q_PROPERTY(double highest READ highest NOTIFY statsChanged)

public:
    explicit HistoryGraph(QQuickItem *parent = nullptr);

    SensorModel *source() const { return m_source; }
    void setSource(SensorModel *source);
    QString key() const { return m_key; }
    void setKey(const QString &key);
    int span() const { return m_span; }
    void setSpan(int seconds);
    QString unit() const { return m_unit; }
    void setUnit(const QString &unit);
    void setLineColor(const QColor &c) { setColor(m_lineColor, c); }
    void setHotColor(const QColor &c) { setColor(m_hotColor, c); }
    void setGridColor(const QColor &c) { setColor(m_gridColor, c); }
    void setTextColor(const QColor &c) { setColor(m_textColor, c); }
    bool pixelated() const { return m_pixelated; }
    void setPixelated(bool pixelated);
    int cell() const { return m_cell; }
    void setCell(int cell);

    bool hasData() const { return m_hasData; }
    double current() const { return m_current; }
    double lowest() const { return m_lowest; }
    double highest() const { return m_highest; }

    // Readings further apart than this are drawn as a gap: the window was
    // paused, or the machine slept.
    static constexpr qint64 gap = 12000;
    // The temperature drawn as a warning line, when the graph reaches it.
    static constexpr double hot = 90;

    void paint(QPainter *painter) override;

signals:
    void sourceChanged();
    void keyChanged();
    void spanChanged();
    void unitChanged();
    void colorsChanged();
    void styleChanged();
    void statsChanged();

private:
    void setColor(QColor &member, const QColor &c);
    void refresh();
    void paintCells(QPainter *painter, const QList<QPointF> &points, double lo, double hi);
    // The points in view, with the one just before it so the line enters
    // from the left edge.
    QList<QPointF> visible() const;

    QPointer<SensorModel> m_source;
    QString m_key;
    int m_span = 300;
    QString m_unit = "°C";
    QColor m_lineColor = QColor("#FFD60A");
    QColor m_hotColor = QColor("#f7768e");
    QColor m_gridColor = QColor("#3a3a40");
    QColor m_textColor = QColor("#5c5c66");
    bool m_pixelated = false;
    int m_cell = 8;
    bool m_hasData = false;
    double m_current = 0, m_lowest = 0, m_highest = 0;
};

// Makes the app's own QML types known, as `import Rig`.
void registerQmlTypes();

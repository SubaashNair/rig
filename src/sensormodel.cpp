#include "sensormodel.h"

#include <QRegularExpression>

#include <QHash>
#include <QLocale>

#include <cmath>

QString SensorModel::formatReading(double value, int decimals, const QString &unit) {
    const QLocale locale;
    // Below what would round to 1,000 KB/s; above it, MB/s.
    if (unit == "MB/s" && std::abs(value) < 0.9995) {
        const double kilobytes = value * 1000;
        return locale.toString(kilobytes, 'f', std::abs(kilobytes) < 9.95 ? 1 : 0) + " KB/s";
    }
    return locale.toString(value, 'f', decimals) + " " + unit;
}

QHash<int, QByteArray> SensorModel::roleNames() const {
    return {{SectionRole, "section"},   {LabelRole, "label"},     {UnitRole, "unit"},
            {DecimalsRole, "decimals"}, {HasValueRole, "hasValue"}, {CurrentRole, "current"},
            {MinimumRole, "minimum"},   {MaximumRole, "maximum"}, {AverageRole, "average"},
            {TextRole, "text"},         {LevelRole, "level"}};
}

int SensorModel::level(const QString &unit, double value) {
    if (unit != "°C")
        return 0;
    return value >= 90 ? 2 : value >= 75 ? 1 : 0;
}

QVariant SensorModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row &r = m_rows[index.row()];
    switch (role) {
    case SectionRole: return r.section;
    case LabelRole: return r.label;
    case UnitRole: return r.unit;
    case DecimalsRole: return r.decimals;
    case HasValueRole: return r.hasValue;
    case CurrentRole: return r.current;
    case MinimumRole: return r.minimum;
    case MaximumRole: return r.maximum;
    case AverageRole: return r.samples > 0 ? r.sum / double(r.samples) : r.current;
    case TextRole: return r.text;
    case LevelRole: return r.hasValue ? level(r.unit, r.current) : 0;
    }
    return {};
}

void SensorModel::take(Row &row, const QVariantMap &reading, qint64 msecs) {
    row.section = reading.value("section").toString();
    row.label = reading.value("label").toString();
    row.unit = reading.value("unit").toString();
    row.decimals = reading.value("decimals").toInt();
    row.text = reading.value("text").toString();
    const bool hasValue = reading.contains("value");
    if (!hasValue) {
        row.hasValue = false;
        row.samples = 0;
        return;
    }
    const double v = reading.value("value").toDouble();
    if (!row.hasValue || row.samples == 0) {
        row.minimum = row.maximum = v;
        row.sum = 0;
        row.samples = 0;
    }
    row.hasValue = true;
    row.current = v;
    row.minimum = qMin(row.minimum, v);
    row.maximum = qMax(row.maximum, v);
    row.sum += v;
    ++row.samples;
    row.history << QPointF(double(msecs), v);
    while (!row.history.isEmpty() && row.history.first().x() < double(msecs - keep))
        row.history.removeFirst();
}

const QList<QPointF> *SensorModel::history(const QString &key) const {
    const auto it = m_index.constFind(key);
    if (it == m_index.constEnd() || !m_rows[*it].hasValue)
        return nullptr;
    return &m_rows[*it].history;
}

QString SensorModel::kindOf(const QString &key) {
    const qsizetype end = key.indexOf(QRegularExpression("[/:]"));
    return end < 0 ? key : key.left(end);
}

void SensorModel::indexRows() {
    m_index.clear();
    QVariantList graphed;
    QVariantList sections;
    QString lastSection;
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &r = m_rows[i];
        m_index.insert(r.key, i);
        if (i == 0 || r.section != lastSection) {
            lastSection = r.section;
            sections << QVariantMap{{"title", r.section}, {"kind", kindOf(r.key)}};
        } else if (sections.last().toMap().value("kind") == "hwmon" && kindOf(r.key) != "hwmon") {
            // A drive's temperature comes from hwmon, but the drive is what
            // the section is about.
            QVariantMap last = sections.last().toMap();
            last["kind"] = kindOf(r.key);
            sections.last() = last;
        }
        if (r.hasValue && isGraphed(r.unit))
            graphed << QVariantMap{{"key", r.key},   {"section", r.section},   {"label", r.label},
                                   {"unit", r.unit}, {"decimals", r.decimals}};
    }
    // A graph takes its section's part, so a drive's temperature is drawn
    // as the drive's.
    QHash<QString, QString> kinds;
    for (const QVariant &v : std::as_const(sections))
        kinds.insert(v.toMap().value("title").toString(), v.toMap().value("kind").toString());
    for (QVariant &v : graphed) {
        QVariantMap g = v.toMap();
        g["kind"] = kinds.value(g.value("section").toString());
        v = g;
    }
    if (sections != m_sections) {
        m_sections = sections;
        emit sectionsChanged();
    }
    if (graphed != m_graphed) {
        m_graphed = graphed;
        emit graphedChanged();
    }
}

void SensorModel::update(const QVariantList &sample) { update(sample, m_clock.elapsed()); }

void SensorModel::update(const QVariantList &sample, qint64 msecs) {
    m_latest = msecs;
    bool sameRows = sample.size() == m_rows.size();
    for (int i = 0; sameRows && i < sample.size(); ++i)
        sameRows = sample[i].toMap().value("key").toString() == m_rows[i].key;

    if (sameRows) {
        for (int i = 0; i < sample.size(); ++i)
            take(m_rows[i], sample[i].toMap(), msecs);
        if (!m_rows.isEmpty())
            emit dataChanged(index(0), index(int(m_rows.size()) - 1));
        // Labels follow the language, and the graphs show them.
        indexRows();
        emit sampled();
        return;
    }

    // A sensor came or went (a GPU woke up): rebuild in the sample's order,
    // so sections stay together, and keep what each surviving row has seen.
    QHash<QString, Row> old;
    for (const Row &r : std::as_const(m_rows))
        old.insert(r.key, r);
    const int before = int(m_rows.size());
    beginResetModel();
    m_rows.clear();
    for (const QVariant &v : sample) {
        const QVariantMap reading = v.toMap();
        Row r = old.value(reading.value("key").toString());
        r.key = reading.value("key").toString();
        take(r, reading, msecs);
        m_rows << r;
    }
    endResetModel();
    indexRows();
    if (before != m_rows.size())
        emit countChanged();
    emit sampled();
}

void SensorModel::resetStatistics() {
    for (Row &r : m_rows) {
        r.minimum = r.maximum = r.current;
        r.sum = r.current;
        r.samples = r.hasValue ? 1 : 0;
    }
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(int(m_rows.size()) - 1));
}

#include "sensormodel.h"

#include <QHash>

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

void SensorModel::take(Row &row, const QVariantMap &reading) {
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
}

void SensorModel::update(const QVariantList &sample) {
    bool sameRows = sample.size() == m_rows.size();
    for (int i = 0; sameRows && i < sample.size(); ++i)
        sameRows = sample[i].toMap().value("key").toString() == m_rows[i].key;

    if (sameRows) {
        for (int i = 0; i < sample.size(); ++i)
            take(m_rows[i], sample[i].toMap());
        if (!m_rows.isEmpty())
            emit dataChanged(index(0), index(int(m_rows.size()) - 1));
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
        take(r, reading);
        m_rows << r;
    }
    endResetModel();
    if (before != m_rows.size())
        emit countChanged();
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

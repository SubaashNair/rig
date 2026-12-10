#include "sensorsection.h"

#include "sensormodel.h"

#include <cmath>
#include <limits>

SensorSection::SensorSection(QObject *parent)
    : QSortFilterProxyModel(parent), m_hottest(std::numeric_limits<double>::quiet_NaN()) {
    connect(this, &QAbstractItemModel::rowsInserted, this, &SensorSection::refresh);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &SensorSection::refresh);
    connect(this, &QAbstractItemModel::modelReset, this, &SensorSection::refresh);
    connect(this, &QAbstractItemModel::dataChanged, this, &SensorSection::refresh);
}

void SensorSection::setSource(SensorModel *source) {
    if (m_source == source)
        return;
    m_source = source;
    setSourceModel(source);
    emit sourceChanged();
    refresh();
}

void SensorSection::setSection(const QString &section) {
    if (m_section == section)
        return;
    m_section = section;
    // Qt 6.9 and later want the filter's change announced before it happens.
    beginFilterChange();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
    emit sectionChanged();
    refresh();
}

bool SensorSection::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const {
    return sourceModel()->index(sourceRow, 0, sourceParent).data(SensorModel::SectionRole).toString() == m_section;
}

void SensorSection::refresh() {
    if (rowCount() != m_count) {
        m_count = rowCount();
        emit countChanged();
    }
    double hottest = std::numeric_limits<double>::quiet_NaN();
    for (int i = 0; i < rowCount(); ++i) {
        const QModelIndex at = index(i, 0);
        if (at.data(SensorModel::UnitRole).toString() == "°C" && at.data(SensorModel::HasValueRole).toBool()) {
            const double v = at.data(SensorModel::CurrentRole).toDouble();
            if (std::isnan(hottest) || v > hottest)
                hottest = v;
        }
    }
    if (hottest != m_hottest && !(std::isnan(hottest) && std::isnan(m_hottest))) {
        m_hottest = hottest;
        emit hottestChanged();
    }
}

#pragma once

#include <QAbstractListModel>
#include <QVariantList>

// The sensors as a table, one row per reading, grouped by section in the
// order the samples give. Each number keeps its lowest, highest and average
// since the window opened, or since the last reset.
class SensorModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        SectionRole = Qt::UserRole + 1,
        LabelRole,
        UnitRole,
        DecimalsRole,
        HasValueRole,
        CurrentRole,
        MinimumRole,
        MaximumRole,
        AverageRole,
        TextRole,
        LevelRole,
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_rows.size()); }

    // Takes a sample from Hardware::sample().
    void update(const QVariantList &sample);
    // Starts the lowest, highest and average over from the current values.
    void resetStatistics();

    // How alarming a temperature is: 0 fine, 1 warm, 2 hot.
    static int level(const QString &unit, double value);

signals:
    void countChanged();

private:
    struct Row {
        QString key, section, label, unit, text;
        int decimals = 0;
        bool hasValue = false;
        double current = 0, minimum = 0, maximum = 0, sum = 0;
        qint64 samples = 0;
    };
    static void take(Row &row, const QVariantMap &reading);

    QList<Row> m_rows;
};

#pragma once

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QHash>
#include <QPointF>
#include <QVariantList>

// The sensors as a table, one row per reading, grouped by section in the
// order the samples give. Each number keeps its lowest, highest and average
// since the window opened, or since the last reset, and the last half hour
// of its readings for the graphs.
class SensorModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // The rows worth a graph, temperatures and throughput, as { key,
    // section, label, unit, decimals }.
    Q_PROPERTY(QVariantList graphed READ graphed NOTIFY graphedChanged)
    // The sections in the order the samples give, as { title, kind }, where
    // kind names the part (cpu, mem, gpu, disk, net, battery, hwmon) so the
    // window can give each its own color.
    Q_PROPERTY(QVariantList sections READ sections NOTIFY sectionsChanged)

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

    explicit SensorModel(QObject *parent = nullptr) : QAbstractListModel(parent) { m_clock.start(); }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(m_rows.size()); }

    QVariantList graphed() const { return m_graphed; }
    QVariantList sections() const { return m_sections; }
    // The part a key reads, from its prefix: "cpu/usage" is cpu, "disk:sda/read" disk.
    static QString kindOf(const QString &key);
    static bool isGraphed(const QString &unit) { return unit == "°C" || unit == "MB/s"; }

    // Takes a sample from Hardware::sample(), taken now or, in tests, at
    // this many milliseconds since the model was made.
    void update(const QVariantList &sample);
    void update(const QVariantList &sample, qint64 msecs);
    // Starts the lowest, highest and average over from the current values.
    void resetStatistics();

    // How alarming a temperature is: 0 fine, 1 warm, 2 hot.
    static int level(const QString &unit, double value);
    Q_INVOKABLE int temperatureLevel(double value) const { return level("°C", value); }

    // A reading as it's shown, in the current language's number format. Rates
    // are kept in MB/s, and shown in KB/s below 1 MB/s, so a quiet network
    // card reads 3.2 KB/s rather than 0.00 MB/s.
    static QString formatReading(double value, int decimals, const QString &unit);
    Q_INVOKABLE QString format(double value, int decimals, const QString &unit) const {
        return formatReading(value, decimals, unit);
    }

    // A row's readings as (milliseconds, value), oldest first; null for a
    // key that isn't a number.
    const QList<QPointF> *history(const QString &key) const;
    // When the latest sample was taken, in the same milliseconds.
    qint64 latest() const { return m_latest; }

    // How much history each row keeps.
    static constexpr qint64 keep = 30 * 60 * 1000;

signals:
    void countChanged();
    void graphedChanged();
    void sectionsChanged();
    // After every sample, once the rows hold it.
    void sampled();

private:
    struct Row {
        QString key, section, label, unit, text;
        int decimals = 0;
        bool hasValue = false;
        double current = 0, minimum = 0, maximum = 0, sum = 0;
        qint64 samples = 0;
        QList<QPointF> history;
    };
    static void take(Row &row, const QVariantMap &reading, qint64 msecs);
    void indexRows();

    QList<Row> m_rows;
    QHash<QString, int> m_index;
    QVariantList m_graphed;
    QVariantList m_sections;
    QElapsedTimer m_clock;
    qint64 m_latest = 0;
};

#pragma once

#include <QAbstractListModel>
#include <QVariantList>

// The processes as a table, filtered by what's typed and sorted by a column.
// It is rebuilt from every sample; the window keeps its place by process ID.
class ProcessModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int total READ total NOTIFY totalChanged)
    // cpu, memory, name, pid or user.
    Q_PROPERTY(QString sortBy READ sortBy WRITE setSortBy NOTIFY sortByChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)

public:
    enum Role {
        PidRole = Qt::UserRole + 1,
        NameRole,
        UserRole,
        CommandRole,
        CpuRole,
        MemoryRole,
        ThreadsRole,
        StartedRole,
        // The share of installed memory, in percent, or -1 when unknown.
        MemoryShareRole,
        // How heavy the CPU and memory use is: 0 light, 1 moderate, 2 heavy.
        CpuLevelRole,
        MemoryLevelRole,
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_rows.size()); }
    int total() const { return int(m_all.size()); }
    QString sortBy() const { return m_sortBy; }
    void setSortBy(const QString &column);
    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);

    // The installed memory in bytes, for each process's share of it.
    void setMemoryTotal(double bytes) { m_memoryTotal = bytes; }

    // A whole thread of an eight-thread machine is 12.5 %: moderate from a
    // little under half a thread's work, heavy from two threads' worth.
    static int cpuLevel(double percent) { return percent >= 25 ? 2 : percent >= 5 ? 1 : 0; }
    // Of installed memory: 2 % of 32 GiB is 650 MiB, 10 % over 3 GiB.
    static int memoryLevel(double percent) { return percent >= 10 ? 2 : percent >= 2 ? 1 : 0; }

    // Takes a sample from Processes::sample().
    void update(const QVariantList &sample);
    // The row showing this process, or -1.
    Q_INVOKABLE int rowOf(int pid) const;
    // { pid, name, started } of a row, for ending it.
    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void countChanged();
    void totalChanged();
    void sortByChanged();
    void filterChanged();
    // After every rebuild, so the window can put its selection back.
    void updated();

private:
    struct Row {
        int pid = 0;
        QString name, user, command;
        double cpu = 0, memory = 0;
        int threads = 0;
        qint64 started = 0;
    };
    void rebuild();

    QList<Row> m_all;
    QList<Row> m_rows;
    QString m_sortBy = "cpu";
    QString m_filter;
    double m_memoryTotal = 0;
};

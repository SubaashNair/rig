#include "processmodel.h"

#include <algorithm>

QHash<int, QByteArray> ProcessModel::roleNames() const {
    return {{PidRole, "pid"},     {NameRole, "name"},     {UserRole, "user"},       {CommandRole, "command"},
            {CpuRole, "cpu"},     {MemoryRole, "memory"}, {ThreadsRole, "threads"}, {StartedRole, "started"},
            {MemoryShareRole, "memoryShare"}, {CpuLevelRole, "cpuLevel"}, {MemoryLevelRole, "memoryLevel"}};
}

QVariant ProcessModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row &r = m_rows[index.row()];
    switch (role) {
    case PidRole: return r.pid;
    case NameRole: return r.name;
    case UserRole: return r.user;
    case CommandRole: return r.command;
    case CpuRole: return r.cpu;
    case MemoryRole: return r.memory;
    case ThreadsRole: return r.threads;
    case StartedRole: return double(r.started);
    case MemoryShareRole: return m_memoryTotal > 0 ? 100.0 * r.memory / m_memoryTotal : -1.0;
    case CpuLevelRole: return cpuLevel(r.cpu);
    case MemoryLevelRole: return m_memoryTotal > 0 ? memoryLevel(100.0 * r.memory / m_memoryTotal) : 0;
    }
    return {};
}

void ProcessModel::setSortBy(const QString &column) {
    static const QStringList columns = {"cpu", "memory", "name", "pid", "user"};
    if (!columns.contains(column) || column == m_sortBy)
        return;
    m_sortBy = column;
    emit sortByChanged();
    rebuild();
}

void ProcessModel::setFilter(const QString &filter) {
    if (filter == m_filter)
        return;
    m_filter = filter;
    emit filterChanged();
    rebuild();
}

void ProcessModel::update(const QVariantList &sample) {
    const int before = total();
    m_all.clear();
    m_all.reserve(sample.size());
    for (const QVariant &v : sample) {
        const QVariantMap m = v.toMap();
        m_all << Row{m.value("pid").toInt(),         m.value("name").toString(),   m.value("user").toString(),
                     m.value("command").toString(),  m.value("cpu").toDouble(),    m.value("memory").toDouble(),
                     m.value("threads").toInt(),     m.value("started").toLongLong()};
    }
    if (before != total())
        emit totalChanged();
    rebuild();
}

void ProcessModel::rebuild() {
    QList<Row> rows;
    const QString needle = m_filter.trimmed();
    for (const Row &r : std::as_const(m_all))
        if (needle.isEmpty() || r.name.contains(needle, Qt::CaseInsensitive)
            || r.command.contains(needle, Qt::CaseInsensitive) || r.user.contains(needle, Qt::CaseInsensitive)
            || QString::number(r.pid) == needle)
            rows << r;

    // The busiest and biggest first; names and users from A; ties by ID, so
    // the order holds still when nothing changed.
    const QString by = m_sortBy;
    std::stable_sort(rows.begin(), rows.end(), [&by](const Row &a, const Row &b) {
        if (by == "cpu" && a.cpu != b.cpu)
            return a.cpu > b.cpu;
        if (by == "memory" && a.memory != b.memory)
            return a.memory > b.memory;
        if (by == "name") {
            if (const int c = a.name.compare(b.name, Qt::CaseInsensitive); c != 0)
                return c < 0;
        }
        if (by == "user") {
            if (const int c = a.user.compare(b.user, Qt::CaseInsensitive); c != 0)
                return c < 0;
        }
        return a.pid < b.pid;
    });

    bool sameOrder = rows.size() == m_rows.size();
    for (qsizetype i = 0; sameOrder && i < rows.size(); ++i)
        sameOrder = rows[i].pid == m_rows[i].pid;
    const int before = count();
    if (sameOrder) {
        m_rows = rows;
        if (!m_rows.isEmpty())
            emit dataChanged(index(0), index(count() - 1));
    } else {
        beginResetModel();
        m_rows = rows;
        endResetModel();
    }
    if (before != count())
        emit countChanged();
    emit updated();
}

int ProcessModel::rowOf(int pid) const {
    for (qsizetype i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].pid == pid)
            return int(i);
    return -1;
}

QVariantMap ProcessModel::get(int row) const {
    if (row < 0 || row >= m_rows.size())
        return {};
    const Row &r = m_rows[row];
    return {{"pid", r.pid}, {"name", r.name}, {"started", double(r.started)}};
}

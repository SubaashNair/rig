#include "processes.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cerrno>
#include <csignal>
#include <pwd.h>
#include <unistd.h>

namespace {

QByteArray readAll(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// /proc/<pid>/stat after the name: the name is in parentheses and may itself
// hold spaces or parentheses, so the fields start after the last ")". The
// list starts at field 3 (state), so field n is at n - 3.
QList<QByteArray> statFields(const QByteArray &stat, QByteArray *name) {
    const qsizetype open = stat.indexOf('(');
    const qsizetype close = stat.lastIndexOf(')');
    if (open < 0 || close < open)
        return {};
    if (name)
        *name = stat.mid(open + 1, close - open - 1);
    return stat.mid(close + 2).trimmed().split(' ');
}

constexpr qint64 kernelThread = 0x00200000; // PF_KTHREAD in the flags field

int threadCount(const QString &proc) {
    // The number of logical CPUs, as /proc/stat lists them.
    int n = 0;
    for (const QByteArray &line : readAll(proc + "/stat").split('\n'))
        if (line.startsWith("cpu") && line.size() > 3 && line[3] >= '0' && line[3] <= '9')
            ++n;
    return qMax(1, n);
}

} // namespace

Processes::Processes(QString proc)
    : m_proc(std::move(proc)), m_ticksPerSecond(sysconf(_SC_CLK_TCK)), m_pageSize(sysconf(_SC_PAGESIZE)) {
    if (m_ticksPerSecond <= 0)
        m_ticksPerSecond = 100;
    if (m_pageSize <= 0)
        m_pageSize = 4096;
}

QString Processes::userName(uint uid) {
    if (const auto it = m_users.constFind(uid); it != m_users.constEnd())
        return *it;
    // getpwuid isn't safe off the main thread; the _r form is.
    passwd entry{};
    passwd *found = nullptr;
    char buffer[4096];
    QString name = QString::number(uid);
    if (getpwuid_r(uid, &entry, buffer, sizeof buffer, &found) == 0 && found)
        name = QString::fromLocal8Bit(found->pw_name);
    m_users.insert(uid, name);
    return name;
}

QVariantList Processes::sample(qint64 msecs) {
    QVariantList out;
    QHash<int, qint64> ticks;
    const double seconds = m_lastTime >= 0 ? (msecs - m_lastTime) / 1000.0 : 0;
    const int threads = threadCount(m_proc);

    const QStringList entries = QDir(m_proc).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        bool numeric = false;
        const int pid = entry.toInt(&numeric);
        if (!numeric || pid <= 0)
            continue;
        const QString dir = m_proc + "/" + entry;
        QByteArray comm;
        const QList<QByteArray> f = statFields(readAll(dir + "/stat"), &comm);
        // A process can exit between listing and reading; it just isn't shown.
        if (f.size() < 22)
            continue;
        if (f[6].toLongLong() & kernelThread)
            continue;
        const qint64 used = f[11].toLongLong() + f[12].toLongLong();
        ticks.insert(pid, used);

        double cpu = 0;
        if (seconds > 0 && m_lastTicks.contains(pid))
            cpu = qBound(0.0,
                         100.0 * double(used - m_lastTicks[pid]) / double(m_ticksPerSecond) / seconds / threads,
                         100.0);

        QByteArray cmdline = readAll(dir + "/cmdline");
        while (cmdline.endsWith('\0'))
            cmdline.chop(1);
        const QString command = QString::fromLocal8Bit(cmdline).replace(QChar('\0'), QChar(' '));
        // The kernel cuts names at 15 characters; the program's own path
        // has the whole one.
        QString name = QString::fromLocal8Bit(comm);
        const QString program = QFileInfo(QString::fromLocal8Bit(cmdline.left(cmdline.indexOf('\0')))).fileName();
        if (name.size() >= 15 && program.startsWith(name))
            name = program;

        out << QVariantMap{{"pid", pid},
                           {"name", name},
                           {"user", userName(QFileInfo(dir).ownerId())},
                           {"command", command.isEmpty() ? name : command},
                           {"cpu", cpu},
                           {"memory", double(f[21].toLongLong()) * double(m_pageSize)},
                           {"threads", f[17].toInt()},
                           {"started", f[19].toLongLong()}};
    }
    m_lastTicks = ticks;
    m_lastTime = msecs;
    return out;
}

Processes::EndResult Processes::end(const QString &proc, int pid, qint64 started, bool force) {
    // 0 and negative IDs signal whole groups, -1 every process there is.
    if (pid <= 1)
        return EndResult::Refused;
    const QList<QByteArray> f = statFields(readAll(proc + "/" + QString::number(pid) + "/stat"), nullptr);
    if (f.size() < 20)
        return EndResult::Gone;
    if (f[19].toLongLong() != started)
        return EndResult::Replaced;
    if (::kill(pid, force ? SIGKILL : SIGTERM) == 0)
        return EndResult::Ended;
    return errno == EPERM ? EndResult::NotAllowed : EndResult::Gone;
}

double Processes::memoryTotal(const QString &proc) {
    for (const QByteArray &line : readAll(proc + "/meminfo").split('\n'))
        if (line.startsWith("MemTotal:"))
            return line.mid(9).trimmed().split(' ').value(0).toDouble() * 1024;
    return 0;
}

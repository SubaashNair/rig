#include "processes.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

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

// systemd writes a unit name's dashes and other characters as \xHH.
QString unescapeUnit(const QString &unit) {
    QString out;
    for (qsizetype i = 0; i < unit.size(); ++i) {
        if (unit[i] == '\\' && i + 3 < unit.size() && unit[i + 1] == 'x') {
            bool ok = false;
            const int code = unit.mid(i + 2, 2).toInt(&ok, 16);
            if (ok) {
                out += QChar(code);
                i += 3;
                continue;
            }
        }
        out += unit[i];
    }
    return out;
}

// A unit's name without its type or instance: superwhisper.service is
// superwhisper, getty@tty1.service is getty.
QString unitStem(const QString &unit) {
    return unescapeUnit(unit.section('.', 0, -2).section('@', 0, 0));
}

// The cgroup v2 path of a process, or systemd's own hierarchy under v1.
QString cgroupPath(const QByteArray &file) {
    QString fallback;
    for (const QByteArray &line : file.split('\n')) {
        if (line.startsWith("0::"))
            return QString::fromUtf8(line.mid(3));
        if (const qsizetype at = line.indexOf(":name=systemd:"); at >= 0)
            fallback = QString::fromUtf8(line.mid(at + 14));
    }
    return fallback;
}

// Terminals: what runs in one is the user's own work at the command line.
bool isTerminal(const QString &appId) {
    static const QStringList terminals = {"ghostty", "com.mitchellh.ghostty", "kitty", "Alacritty", "alacritty",
                                          "foot", "footclient", "org.wezfurlong.wezterm", "wezterm",
                                          "xdg-terminal-exec", "org.gnome.Console", "org.gnome.Ptyxis"};
    for (const QString &t : terminals)
        if (appId == t || appId.startsWith(t + "-"))
            return true;
    return false;
}

} // namespace

Processes::Placement Processes::place(const QString &cgroup, uint uid) {
    if (cgroup.isEmpty())
        return {uid < 1000 ? "system" : "apps", {}};
    const QStringList parts = cgroup.split('/', Qt::SkipEmptyParts);

    if (const qsizetype appSlice = parts.indexOf("app.slice"); appSlice >= 0) {
        // The unit under app.slice, past any slices it groups apps in.
        QString unit;
        for (qsizetype i = appSlice + 1; i < parts.size() && unit.isEmpty(); ++i)
            if (!parts[i].endsWith(".slice"))
                unit = parts[i];
        if (unit.isEmpty())
            return {"desktop", {}};
        // A service the user enabled runs under its own name.
        if (!unit.startsWith("app-"))
            return {"background", unitStem(unit)};
        // A program the launcher started runs in a unit of its own:
        // app-[<desktop>-]<app ID>[@<random> or -<random>].scope or .service.
        QString id = unit.mid(4).section('.', 0, -2).section('@', 0, 0);
        static const QRegularExpression random("-([0-9a-f]{6,}|[0-9]+)$");
        id.remove(random);
        id = unescapeUnit(id);
        static const QStringList desktops = {"Hyprland", "niri", "sway", "GNOME", "KDE", "river", "wayfire", "labwc"};
        for (const QString &d : desktops)
            if (id.startsWith(d + "-")) {
                id = id.mid(d.size() + 1);
                break;
            }
        if (isTerminal(id))
            return {"terminals", id};
        if (id.startsWith("omarchy"))
            return {"desktop", id};
        return {"apps", id};
    }
    if (parts.isEmpty() || parts.contains("system.slice") || parts.first() == "init.scope") {
        for (const QString &part : parts)
            if (part.endsWith(".service"))
                return {"system", unitStem(part)};
        return {"system", {}};
    }
    // The session's services, the login session and the user's own service
    // manager.
    return {"desktop", {}};
}

QString Processes::appName(const QString &appId) {
    if (appId.isEmpty())
        return {};
    if (const auto it = m_appNames.constFind(appId); it != m_appNames.constEnd())
        return *it;
    QString name;
    for (const QString &dir : std::as_const(m_applicationDirs)) {
        QFile file(dir + "/" + appId + ".desktop");
        if (!file.open(QIODevice::ReadOnly))
            continue;
        bool entry = false;
        for (const QByteArray &raw : file.readAll().split('\n')) {
            const QByteArray line = raw.trimmed();
            if (line.startsWith('['))
                entry = line == "[Desktop Entry]";
            else if (entry && line.startsWith("Name=")) {
                name = QString::fromUtf8(line.mid(5)).trimmed();
                break;
            }
        }
        if (!name.isEmpty())
            break;
    }
    m_appNames.insert(appId, name);
    return name;
}

Processes::Processes(QString proc)
    : m_proc(std::move(proc)), m_ticksPerSecond(sysconf(_SC_CLK_TCK)), m_pageSize(sysconf(_SC_PAGESIZE)) {
    if (m_ticksPerSecond <= 0)
        m_ticksPerSecond = 100;
    if (m_pageSize <= 0)
        m_pageSize = 4096;
    m_applicationDirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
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

        // Apps go by the name the launcher shows, services and Omarchy's
        // helpers by their unit, and the rest by the program's own name.
        const uint uid = QFileInfo(dir).ownerId();
        const Placement placed = place(cgroupPath(readAll(dir + "/cgroup")), uid);
        QString group;
        if (placed.category == "apps")
            group = appName(placed.unit);
        else if (placed.category != "terminals")
            group = placed.unit;
        if (group.isEmpty())
            group = name;

        out << QVariantMap{{"pid", pid},
                           {"name", name},
                           {"user", userName(uid)},
                           {"command", command.isEmpty() ? name : command},
                           {"cpu", cpu},
                           {"memory", double(f[21].toLongLong()) * double(m_pageSize)},
                           {"threads", f[17].toInt()},
                           {"started", f[19].toLongLong()},
                           {"category", placed.category},
                           {"group", group}};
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

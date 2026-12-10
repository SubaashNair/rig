#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>

// The running programs, read from /proc: each one's name, owner, share of the
// whole machine's CPU, memory and threads. Kernel threads are left out; they
// aren't programs anyone started, and there are a hundred of them.
class Processes {
public:
    explicit Processes(QString proc = "/proc");

    // One map per process: { pid, name, user, command, cpu, memory, threads,
    // started, category, group }. `msecs` is a steady clock; CPU shares are
    // the time each process ran since the last call, so the first call
    // reports none.
    QVariantList sample(qint64 msecs);
    // Forgets the last sample, so the next one reports no CPU share rather
    // than an average over the time nobody was looking.
    void reset() { m_lastTime = -1; m_lastTicks.clear(); }

    enum class EndResult { Ended, Gone, Replaced, NotAllowed, Refused };
    // Sends SIGTERM, or SIGKILL when forced, to the process with this ID, if
    // it is still the one that started at `started` (in clock ticks after
    // boot): an ID freed by an exited process can be handed to a new one, and
    // that one must never be ended by mistake.
    static EndResult end(const QString &proc, int pid, qint64 started, bool force);
    // The installed memory in bytes, from meminfo; 0 when it can't be read.
    static double memoryTotal(const QString &proc);

    // Where a process belongs, from the systemd unit it runs in: "apps" (a
    // program the user opened), "terminals" (what runs in a terminal),
    // "background" (the user's own services), "desktop" (the session: the
    // compositor, portals, audio, Omarchy's helpers) or "system" (the
    // machine's services). `unit` is the service's name, or the app's ID for
    // an app, a terminal or an Omarchy helper, or empty.
    struct Placement {
        QString category;
        QString unit;
    };
    // `cgroup` is the path in /proc/<pid>/cgroup. Without one (no systemd),
    // the system's own users run the system and everyone else apps.
    static Placement place(const QString &cgroup, uint uid);
    // Where desktop entries are looked up, to name apps as the launcher does.
    void setApplicationDirs(const QStringList &dirs) {
        m_applicationDirs = dirs;
        m_appNames.clear();
    }

private:
    QString userName(uint uid);
    // The desktop entry's Name for an app ID, or empty when it has none.
    QString appName(const QString &appId);

    QString m_proc;
    QHash<int, qint64> m_lastTicks; // pid → utime + stime
    qint64 m_lastTime = -1;
    QHash<uint, QString> m_users;
    QHash<QString, QString> m_appNames;
    QStringList m_applicationDirs;
    long m_ticksPerSecond;
    long m_pageSize;
};

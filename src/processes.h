#pragma once

#include <QHash>
#include <QString>
#include <QVariantList>

// The running programs, read from /proc: each one's name, owner, share of the
// whole machine's CPU, memory and threads. Kernel threads are left out; they
// aren't programs anyone started, and there are a hundred of them.
class Processes {
public:
    explicit Processes(QString proc = "/proc");

    // One map per process: { pid, name, user, command, cpu, memory, threads,
    // started }. `msecs` is a steady clock; CPU shares are the time each
    // process ran since the last call, so the first call reports none.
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

private:
    QString userName(uint uid);

    QString m_proc;
    QHash<int, qint64> m_lastTicks; // pid → utime + stime
    qint64 m_lastTime = -1;
    QHash<uint, QString> m_users;
    long m_ticksPerSecond;
    long m_pageSize;
};

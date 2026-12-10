#include "backend.h"

#include "sampler.h"

#include <QTimer>

Backend::Backend(HardwareRoots roots, QObject *parent) : QObject(parent), m_proc(roots.proc) {
    m_processes.setMemoryTotal(Processes::memoryTotal(m_proc));
    m_sampler = new Sampler(std::move(roots));
    m_sampler->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_sampler, &QObject::deleteLater);
    connect(m_sampler, &Sampler::sampled, this, [this](const QVariantList &sample) {
        // A sample that was on its way when the user paused still counts as
        // the last one before the pause, so the numbers match what was seen.
        m_sensors.update(sample);
    });
    connect(m_sampler, &Sampler::processesSampled, this, [this](const QVariantList &processes) {
        // One that was on its way as the view closed is of no use.
        if (m_processesShown)
            m_processes.update(processes);
    });
    connect(m_sampler, &Sampler::summarized, this, [this](const QVariantList &summary) {
        m_summary = summary;
        emit summaryChanged();
    });
    m_thread.setObjectName("rig sampler");
    m_thread.start();
    QMetaObject::invokeMethod(m_sampler, &Sampler::summarize, Qt::QueuedConnection);
    // Usage is the change since the last reading; a quarter of a second in
    // there is enough of one, so the first sample already has every row.
    QTimer::singleShot(250, this, [this] {
        QMetaObject::invokeMethod(m_sampler, &Sampler::sampleNow, Qt::QueuedConnection);
    });
    applyInterval();
}

Backend::~Backend() {
    m_thread.quit();
    m_thread.wait();
}

int Backend::interval() const { return m_paused ? 0 : m_active ? 1000 : 5000; }

void Backend::applyInterval() {
    QMetaObject::invokeMethod(m_sampler, "setInterval", Qt::QueuedConnection, Q_ARG(int, interval()));
    emit intervalChanged();
}

void Backend::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    applyInterval();
    // Coming back to the window shows fresh numbers at once.
    if (active && !m_paused)
        QMetaObject::invokeMethod(m_sampler, &Sampler::sampleNow, Qt::QueuedConnection);
}

void Backend::setProcessesShown(bool shown) {
    if (shown == m_processesShown)
        return;
    m_processesShown = shown;
    emit processesShownChanged();
    QMetaObject::invokeMethod(m_sampler, "setProcessesEnabled", Qt::QueuedConnection, Q_ARG(bool, shown));
}

QString Backend::endProcess(int pid, double started, const QString &name, bool force) {
    switch (Processes::end(m_proc, pid, qint64(started), force)) {
    case Processes::EndResult::Ended:
        return force ? tr("Forced %1 to quit").arg(name) : tr("Asked %1 to quit").arg(name);
    case Processes::EndResult::Gone:
        return tr("%1 has already quit").arg(name);
    case Processes::EndResult::Replaced:
        return tr("%1 has already quit, and another process now has its ID").arg(name);
    case Processes::EndResult::NotAllowed:
        return tr("%1 belongs to another user or the system, so it can't be ended from here").arg(name);
    case Processes::EndResult::Refused:
        break;
    }
    return tr("%1 can't be ended").arg(name);
}

void Backend::togglePause() {
    m_paused = !m_paused;
    emit pausedChanged();
    applyInterval();
}

void Backend::languageChanged() {
    QMetaObject::invokeMethod(m_sampler, &Sampler::summarize, Qt::QueuedConnection);
    QMetaObject::invokeMethod(m_sampler, &Sampler::sampleNow, Qt::QueuedConnection);
}

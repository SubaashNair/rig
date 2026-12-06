#include "backend.h"

#include "sampler.h"

#include <QTimer>

Backend::Backend(HardwareRoots roots, QObject *parent) : QObject(parent) {
    m_sampler = new Sampler(std::move(roots));
    m_sampler->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_sampler, &QObject::deleteLater);
    connect(m_sampler, &Sampler::sampled, this, [this](const QVariantList &sample) {
        // A sample that was on its way when the user paused still counts as
        // the last one before the pause, so the numbers match what was seen.
        m_sensors.update(sample);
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

void Backend::togglePause() {
    m_paused = !m_paused;
    emit pausedChanged();
    applyInterval();
}

void Backend::languageChanged() {
    QMetaObject::invokeMethod(m_sampler, &Sampler::summarize, Qt::QueuedConnection);
    QMetaObject::invokeMethod(m_sampler, &Sampler::sampleNow, Qt::QueuedConnection);
}

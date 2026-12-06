#include "sampler.h"

void Sampler::setInterval(int milliseconds) {
    // Made here, on the worker thread, so its timeouts arrive here too.
    if (!m_timer) {
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, &Sampler::sampleNow);
    }
    if (milliseconds <= 0) {
        m_timer->stop();
        return;
    }
    if (!m_timer->isActive() || m_timer->interval() != milliseconds)
        m_timer->start(milliseconds);
}

void Sampler::sampleNow() {
    emit sampled(m_hardware.sample());
    if (m_processesEnabled)
        emit processesSampled(m_processes.sample(m_clock.elapsed()));
}

void Sampler::setProcessesEnabled(bool enabled) {
    if (enabled == m_processesEnabled)
        return;
    m_processesEnabled = enabled;
    if (enabled) {
        m_processes.reset();
        emit processesSampled(m_processes.sample(m_clock.elapsed()));
    }
}

void Sampler::summarize() { emit summarized(m_hardware.summary()); }

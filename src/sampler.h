#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <QElapsedTimer>

#include "hardware.h"
#include "processes.h"

// Reads the hardware on a worker thread, on a timer, and hands each sample
// back as a signal. Its slots are called queued from the GUI thread.
class Sampler : public QObject {
    Q_OBJECT

public:
    explicit Sampler(HardwareRoots roots, QObject *parent = nullptr)
        : QObject(parent), m_hardware(roots), m_processes(roots.proc) {
        m_clock.start();
    }

public slots:
    // Starts the timer at this interval, in milliseconds; 0 stops it.
    void setInterval(int milliseconds);
    void sampleNow();
    void summarize();
    // Processes are only read while someone is looking at them.
    void setProcessesEnabled(bool enabled);

signals:
    void sampled(const QVariantList &sample);
    void summarized(const QVariantList &summary);
    void processesSampled(const QVariantList &processes);

private:
    Hardware m_hardware;
    Processes m_processes;
    QElapsedTimer m_clock;
    bool m_processesEnabled = false;
    QTimer *m_timer = nullptr;
};

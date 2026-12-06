#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include "hardware.h"

// Reads the hardware on a worker thread, on a timer, and hands each sample
// back as a signal. Its slots are called queued from the GUI thread.
class Sampler : public QObject {
    Q_OBJECT

public:
    explicit Sampler(HardwareRoots roots, QObject *parent = nullptr)
        : QObject(parent), m_hardware(std::move(roots)) {}

public slots:
    // Starts the timer at this interval, in milliseconds; 0 stops it.
    void setInterval(int milliseconds);
    void sampleNow();
    void summarize();

signals:
    void sampled(const QVariantList &sample);
    void summarized(const QVariantList &summary);

private:
    Hardware m_hardware;
    QTimer *m_timer = nullptr;
};

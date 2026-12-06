#pragma once

#include <QObject>
#include <QThread>
#include <QVariantList>

#include "hardware.h"
#include "sensormodel.h"

class Sampler;

// What the window shows: the summary of the machine, and the sensors table,
// sampled every second while the window is in front and every five seconds
// behind other windows, so the lowest and highest still catch a game or a
// build that ran meanwhile.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(SensorModel *sensors READ sensors CONSTANT)
    Q_PROPERTY(QVariantList summary READ summary NOTIFY summaryChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int interval READ interval NOTIFY intervalChanged)

public:
    explicit Backend(HardwareRoots roots = {}, QObject *parent = nullptr);
    ~Backend() override;

    SensorModel *sensors() { return &m_sensors; }
    QVariantList summary() const { return m_summary; }
    bool paused() const { return m_paused; }
    bool active() const { return m_active; }
    void setActive(bool active);
    // Milliseconds between samples, or 0 while paused.
    int interval() const;

    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void resetStatistics() { m_sensors.resetStatistics(); }

public slots:
    // Labels and the summary are written in the language of the moment.
    void languageChanged();

signals:
    void summaryChanged();
    void pausedChanged();
    void activeChanged();
    void intervalChanged();

private:
    void applyInterval();

    SensorModel m_sensors;
    QVariantList m_summary;
    QThread m_thread;
    Sampler *m_sampler = nullptr;
    bool m_paused = false;
    bool m_active = true;
};

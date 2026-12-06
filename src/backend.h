#pragma once

#include <QObject>
#include <QThread>
#include <QVariantList>

#include "hardware.h"
#include "processmodel.h"
#include "sensormodel.h"

class Sampler;

// What the window shows: the summary of the machine, the sensors table and
// its history, sampled every second while the window is in front and every
// five seconds behind other windows, so the lowest and highest still catch a
// game or a build that ran meanwhile; and the processes, read only while
// they are on screen.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(SensorModel *sensors READ sensors CONSTANT)
    Q_PROPERTY(QVariantList summary READ summary NOTIFY summaryChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int interval READ interval NOTIFY intervalChanged)
    Q_PROPERTY(ProcessModel *processes READ processes CONSTANT)
    Q_PROPERTY(bool processesShown READ processesShown WRITE setProcessesShown NOTIFY processesShownChanged)

public:
    explicit Backend(HardwareRoots roots = {}, QObject *parent = nullptr);
    ~Backend() override;

    SensorModel *sensors() { return &m_sensors; }
    ProcessModel *processes() { return &m_processes; }
    bool processesShown() const { return m_processesShown; }
    void setProcessesShown(bool shown);
    QVariantList summary() const { return m_summary; }
    bool paused() const { return m_paused; }
    bool active() const { return m_active; }
    void setActive(bool active);
    // Milliseconds between samples, or 0 while paused.
    int interval() const;

    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void resetStatistics() { m_sensors.resetStatistics(); }
    // Asks a process to quit, or makes it when forced, and says how it went.
    // `started` is when the process began, from the process list, so a new
    // process that took over its ID is left alone.
    Q_INVOKABLE QString endProcess(int pid, double started, const QString &name, bool force);

public slots:
    // Labels and the summary are written in the language of the moment.
    void languageChanged();

signals:
    void summaryChanged();
    void pausedChanged();
    void activeChanged();
    void intervalChanged();
    void processesShownChanged();

private:
    void applyInterval();

    SensorModel m_sensors;
    ProcessModel m_processes;
    QString m_proc;
    bool m_processesShown = false;
    QVariantList m_summary;
    QThread m_thread;
    Sampler *m_sampler = nullptr;
    bool m_paused = false;
    bool m_active = true;
};

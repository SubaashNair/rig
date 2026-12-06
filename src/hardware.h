#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QString>
#include <QVariantList>

// Where the machine's facts are read from. Tests point these at a fake tree.
struct HardwareRoots {
    QString sys = "/sys";
    QString proc = "/proc";
    QString osRelease = "/etc/os-release";
    QString pciIds = "/usr/share/hwdata/pci.ids";
    QString nvidiaSmi = "nvidia-smi";
};

// Reads the machine: a summary of what's in it, and one sample of every
// sensor. Everything comes from sysfs and procfs, which need no root; the one
// tool it runs is nvidia-smi, and only for an NVIDIA GPU that is awake. It is
// slow enough in places (an NVMe temperature is a command to the drive) that
// it runs on a worker thread.
class Hardware {
public:
    explicit Hardware(HardwareRoots roots = {});

    // Cards of { title, rows: [{ label, value }] } for the summary page.
    QVariantList summary();

    // One reading per sensor: { key, section, label, unit, decimals, value }
    // for a number, or { key, section, label, text } for a state. Keys stay
    // the same from one sample to the next; labels follow the language.
    QVariantList sample();
    // The same, taken at this many milliseconds since the Hardware was made,
    // which is what disk and network rates are worked out from. Tests pass
    // their own times.
    QVariantList sample(qint64 msecs);

private:
    struct CpuTimes {
        qint64 idle = 0;
        qint64 total = 0;
    };
    struct Counters {
        double in = 0;  // bytes read, or received
        double out = 0; // bytes written, or sent
    };
    struct Disk {
        QString name;   // nvme0n1
        QString model;
        QString device; // canonical path, which its temperature chip shares
    };
    struct Gpu {
        QString path; // the PCI device directory
        QString vendor;
        QString name;
        QString driver;
    };

    QHash<QString, CpuTimes> readCpuTimes() const;
    QList<Gpu> gpus();
    QString pciName(const QString &vendor, const QString &device);
    void sampleCpu(QVariantList &out);
    void sampleMemory(QVariantList &out);
    void sampleGpus(QVariantList &out);
    void sampleDisks(QVariantList &out, qint64 msecs);
    void sampleNetwork(QVariantList &out, qint64 msecs);
    void sampleHwmon(QVariantList &out);
    QList<Disk> disks() const;
    QHash<QString, Counters> readDiskCounters() const;
    QHash<QString, Counters> readNetworkCounters() const;
    QStringList networkInterfaces() const;
    void sampleBatteries(QVariantList &out);
    QString hwmonSection(const QString &dir, const QString &name) const;

    HardwareRoots m_roots;
    QHash<QString, CpuTimes> m_lastCpu;
    QHash<QString, QString> m_pciNames;
    QList<Gpu> m_gpus;
    bool m_gpusRead = false;
    double m_lastEnergy = -1;
    QElapsedTimer m_energyClock;
    QElapsedTimer m_clock;
    QHash<QString, Counters> m_lastDisk, m_lastNetwork;
    qint64 m_lastDiskTime = 0, m_lastNetworkTime = 0;
};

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

private:
    struct CpuTimes {
        qint64 idle = 0;
        qint64 total = 0;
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
    void sampleHwmon(QVariantList &out);
    void sampleBatteries(QVariantList &out);
    QString hwmonSection(const QString &dir, const QString &name) const;

    HardwareRoots m_roots;
    QHash<QString, CpuTimes> m_lastCpu;
    QHash<QString, QString> m_pciNames;
    QList<Gpu> m_gpus;
    bool m_gpusRead = false;
    double m_lastEnergy = -1;
    QElapsedTimer m_energyClock;
};

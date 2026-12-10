#include "hardware.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSysInfo>

#include <algorithm>

namespace {

// Hardware isn't a QObject; its texts translate in their own context, and the
// catalog tests find them by this name.
const auto tr = [](const char *text) { return QCoreApplication::translate("Hardware", text); };

QString readText(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll()).trimmed();
}

bool readNumber(const QString &path, double *value) {
    bool ok = false;
    const QString text = readText(path);
    *value = text.toDouble(&ok);
    return ok && !text.isEmpty();
}

QString canonical(const QString &path) { return QFileInfo(path).canonicalFilePath(); }

QVariantMap number(const QString &key, const QString &section, const QString &label, double value,
                   const QString &unit, int decimals) {
    return {{"key", key}, {"section", section}, {"label", label}, {"value", value}, {"unit", unit},
            {"decimals", decimals}};
}

QVariantMap state(const QString &key, const QString &section, const QString &label, const QString &text) {
    return {{"key", key}, {"section", section}, {"label", label}, {"text", text}};
}

QVariantMap row(const QString &label, const QString &value) { return {{"label", label}, {"value", value}}; }

// A card of the summary: the part it's about (cpu, system, mem, gpu, disk,
// battery, os) so the window can color it, and the row it leads with, set
// large in its header.
QVariantMap summaryCard(const QString &kind, const QString &title, const QVariantList &rows,
                        const QString &headlineLabel = {}) {
    QVariantMap card{{"kind", kind}, {"title", title}, {"rows", rows}};
    for (const QVariant &r : rows)
        if (!headlineLabel.isEmpty() && r.toMap().value("label").toString() == headlineLabel) {
            card["headline"] = r.toMap().value("value");
            card["headlineLabel"] = headlineLabel;
            break;
        }
    return card;
}

QString dataSize(double bytes) { return QLocale().formattedDataSize(qint64(bytes), 1, QLocale::DataSizeIecFormat); }

QString megahertz(double mhz) { return QLocale().toString(qRound(mhz)) + " MHz"; }

// The numbered entries of a sysfs directory (cpu0, cpu1, … ; hwmon0, …) in
// numeric order, so cpu10 comes after cpu9.
QStringList numbered(const QString &dir, const QString &prefix) {
    QStringList found;
    static const QRegularExpression digits("^[0-9]+$");
    for (const QString &entry : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System))
        if (entry.startsWith(prefix) && digits.match(entry.mid(prefix.size())).hasMatch())
            found << entry;
    std::sort(found.begin(), found.end(), [&](const QString &a, const QString &b) {
        return a.mid(prefix.size()).toInt() < b.mid(prefix.size()).toInt();
    });
    return found;
}

QString shortVendor(const QString &id) {
    if (id == "10de")
        return "NVIDIA";
    if (id == "8086")
        return "Intel";
    if (id == "1002")
        return "AMD";
    return {};
}

// The CPU's own temperature chips go in the processor's section.
bool isCpuChip(const QString &name) { return name == "coretemp" || name == "k10temp" || name == "zenpower"; }

struct Chip {
    QString dir;
    QString name;
    QString device;
};

QList<Chip> chips(const QString &sys) {
    QList<Chip> found;
    const QString base = sys + "/class/hwmon";
    for (const QString &entry : numbered(base, "hwmon")) {
        const QString dir = base + "/" + entry;
        found << Chip{dir, readText(dir + "/name"), canonical(dir + "/device")};
    }
    return found;
}

// Reads a chip's temperatures, fans, voltages, power and currents, in that
// order and numbered within each, labelled as the driver labels them.
void readChip(const Chip &chip, const QString &section, QVariantList &out) {
    struct Kind {
        QString prefix;
        double scale;
        QString unit;
        int decimals;
    };
    static const QList<Kind> kinds = {{"temp", 1000, "°C", 1},
                                      {"fan", 1, "RPM", 0},
                                      {"in", 1000, "V", 3},
                                      {"power", 1000000, "W", 1},
                                      {"curr", 1000, "A", 2}};
    static const QRegularExpression item("^([a-z]+)([0-9]+)_(input|average)$");

    const QStringList files = QDir(chip.dir).entryList(QDir::Files | QDir::System);
    const QString chipKey = "hwmon:" + QFileInfo(chip.dir).fileName() + "/";
    for (const Kind &kind : kinds) {
        QMap<int, QString> found; // number → file, input preferred over average
        for (const QString &file : files) {
            const auto match = item.match(file);
            if (!match.hasMatch() || match.captured(1) != kind.prefix)
                continue;
            const int n = match.captured(2).toInt();
            if (!found.contains(n) || match.captured(3) == "input")
                found[n] = file;
        }
        for (auto it = found.begin(); it != found.end(); ++it) {
            double raw = 0;
            if (!readNumber(chip.dir + "/" + it.value(), &raw))
                continue;
            const double value = raw / kind.scale;
            // Absent probes report absurd values: -273 °C, or 0 °C on some boards.
            if (kind.prefix == "temp" && (value <= -60 || value >= 200))
                continue;
            QString label = readText(chip.dir + "/" + kind.prefix + QString::number(it.key()) + "_label");
            if (label.isEmpty()) {
                const bool alone = found.size() == 1;
                if (kind.prefix == "temp")
                    label = alone ? tr("Temperature") : tr("Temperature %1").arg(it.key());
                else if (kind.prefix == "fan")
                    label = tr("Fan %1").arg(it.key());
                else if (kind.prefix == "in")
                    label = tr("Voltage %1").arg(it.key());
                else if (kind.prefix == "power")
                    label = alone ? tr("Power") : tr("Power %1").arg(it.key());
                else
                    label = tr("Current %1").arg(it.key());
            }
            out << number(chipKey + kind.prefix + QString::number(it.key()), section, label, value, kind.unit,
                          kind.decimals);
        }
    }
}

} // namespace

Hardware::Hardware(HardwareRoots roots) : m_roots(std::move(roots)) {
    m_lastCpu = readCpuTimes();
    m_lastDisk = readDiskCounters();
    m_lastNetwork = readNetworkCounters();
    m_clock.start();
}

namespace {
const QRegularExpression &notADisk() {
    static const QRegularExpression skip("^(loop|ram|zram|dm-|md|sr|fd)");
    return skip;
}
} // namespace

QList<Hardware::Disk> Hardware::disks() const {
    QList<Disk> found;
    const QString block = m_roots.sys + "/block";
    for (const QString &name : QDir(block).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        if (notADisk().match(name).hasMatch())
            continue;
        double sectors = 0;
        if (!readNumber(block + "/" + name + "/size", &sectors) || sectors <= 0)
            continue;
        QString model = readText(block + "/" + name + "/device/model");
        if (model.isEmpty())
            model = name;
        found << Disk{name, model, canonical(block + "/" + name + "/device")};
    }
    return found;
}

QHash<QString, Hardware::Counters> Hardware::readDiskCounters() const {
    // major minor name reads merged sectors-read ms writes merged sectors-written …;
    // a sector here is always 512 bytes, whatever the drive's own.
    QHash<QString, Counters> counters;
    QFile file(m_roots.proc + "/diskstats");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return counters;
    for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
        const QStringList f = line.simplified().split(' ');
        if (f.size() >= 10)
            counters.insert(f[2], Counters{f[5].toDouble() * 512, f[9].toDouble() * 512});
    }
    return counters;
}

QHash<QString, Hardware::Counters> Hardware::readNetworkCounters() const {
    // "  wlp3s0: rx-bytes packets … (8 receive fields) tx-bytes …"
    QHash<QString, Counters> counters;
    QFile file(m_roots.proc + "/net/dev");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return counters;
    for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
        const int colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QStringList f = line.mid(colon + 1).simplified().split(' ');
        if (f.size() >= 9)
            counters.insert(line.left(colon).trimmed(), Counters{f[0].toDouble(), f[8].toDouble()});
    }
    return counters;
}

QStringList Hardware::networkInterfaces() const {
    // Real network cards, connected: not loopback, bridges, containers' veths
    // or a cable that isn't plugged in.
    QStringList found;
    const QString net = m_roots.sys + "/class/net";
    for (const QString &name : QDir(net).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        const QString dir = net + "/" + name;
        if (QFileInfo::exists(dir + "/device") && readText(dir + "/operstate") == "up")
            found << name;
    }
    return found;
}

QHash<QString, Hardware::CpuTimes> Hardware::readCpuTimes() const {
    QHash<QString, CpuTimes> times;
    QFile file(m_roots.proc + "/stat");
    if (!file.open(QIODevice::ReadOnly))
        return times;
    for (const QByteArray &line : file.readAll().split('\n')) {
        if (!line.startsWith("cpu"))
            continue;
        const QList<QByteArray> fields = line.simplified().split(' ');
        if (fields.size() < 5)
            continue;
        CpuTimes t;
        // user nice system idle iowait irq softirq steal; guest time is already in user.
        for (int i = 1; i < fields.size() && i <= 8; ++i) {
            const qint64 v = fields[i].toLongLong();
            t.total += v;
            if (i == 4 || i == 5)
                t.idle += v;
        }
        times.insert(QString::fromLatin1(fields[0]), t);
    }
    return times;
}

QString Hardware::pciName(const QString &vendor, const QString &device) {
    const QString id = vendor + ":" + device;
    if (m_pciNames.contains(id))
        return m_pciNames[id];

    // pci.ids lists each vendor at the start of a line and its devices
    // indented by one tab beneath it.
    QString vendorName, deviceName;
    QFile file(m_roots.pciIds);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        bool inVendor = false;
        while (!file.atEnd()) {
            const QString line = QString::fromUtf8(file.readLine()).chopped(1);
            if (line.isEmpty() || line.startsWith('#'))
                continue;
            if (!line.startsWith('\t')) {
                if (inVendor)
                    break;
                if (line.startsWith(vendor + "  ")) {
                    inVendor = true;
                    vendorName = line.mid(6);
                }
            } else if (inVendor && !line.startsWith("\t\t") && line.mid(1).startsWith(device + "  ")) {
                deviceName = line.mid(7);
                break;
            }
        }
    }

    // "GP107M [GeForce GTX 1050 Ti Mobile]" reads better as what's in brackets.
    static const QRegularExpression bracketed("\\[(.+)\\]");
    if (const auto match = bracketed.match(deviceName); match.hasMatch())
        deviceName = match.captured(1);
    QString brand = shortVendor(vendor);
    if (brand.isEmpty())
        brand = vendorName.isEmpty() ? vendor : vendorName;
    QString name = deviceName.isEmpty() ? brand + " " + tr("device %1").arg(device)
                   : deviceName.startsWith(brand) ? deviceName
                                                   : brand + " " + deviceName;
    m_pciNames.insert(id, name);
    return name;
}

QList<Hardware::Gpu> Hardware::gpus() {
    if (m_gpusRead)
        return m_gpus;
    m_gpusRead = true;
    const QString base = m_roots.sys + "/class/drm";
    QSet<QString> seen;
    QHash<QString, int> names;
    for (const QString &card : numbered(base, "card")) {
        const QString device = canonical(base + "/" + card + "/device");
        if (device.isEmpty() || seen.contains(device))
            continue;
        seen.insert(device);
        const QString vendor = readText(device + "/vendor").remove("0x");
        const QString id = readText(device + "/device").remove("0x");
        if (vendor.isEmpty())
            continue;
        Gpu gpu{device, vendor, pciName(vendor, id), QFileInfo(canonical(device + "/driver")).fileName()};
        // Two of the same card need telling apart.
        if (const int n = ++names[gpu.name]; n > 1)
            gpu.name += " #" + QString::number(n);
        m_gpus << gpu;
    }
    return m_gpus;
}

QVariantList Hardware::summary() {
    QVariantList cards;
    const QString sys = m_roots.sys;

    // Processor.
    {
        QVariantList rows;
        QString model;
        int threads = 0;
        QSet<QString> cores;
        QString physical, microcode;
        QFile file(m_roots.proc + "/cpuinfo");
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
                const QString key = line.section(':', 0, 0).trimmed();
                const QString value = line.section(':', 1).trimmed();
                if (key == "processor")
                    ++threads;
                else if (key == "model name" && model.isEmpty())
                    model = value;
                else if (key == "physical id")
                    physical = value;
                else if (key == "core id")
                    cores.insert(physical + "/" + value);
                else if (key == "microcode" && microcode.isEmpty())
                    microcode = value;
            }
        }
        rows << row(tr("Model"), model.isEmpty() ? tr("Unknown") : model);
        if (!cores.isEmpty())
            rows << row(tr("Cores"), QLocale().toString(cores.size()));
        if (threads > 0)
            rows << row(tr("Threads"), QLocale().toString(threads));
        const QString cpufreq = sys + "/devices/system/cpu/cpu0/cpufreq/";
        double khz = 0;
        if (readNumber(cpufreq + "base_frequency", &khz))
            rows << row(tr("Base clock"), megahertz(khz / 1000));
        if (readNumber(cpufreq + "cpuinfo_max_freq", &khz))
            rows << row(tr("Max clock"), megahertz(khz / 1000));
        const QString cache = sys + "/devices/system/cpu/cpu0/cache";
        for (const QString &index : numbered(cache, "index")) {
            const QString dir = cache + "/" + index + "/";
            const QString level = readText(dir + "level");
            const QString type = readText(dir + "type");
            QString size = readText(dir + "size");
            if (size.endsWith('K'))
                size = dataSize(size.chopped(1).toDouble() * 1024);
            QString label = type == "Data" ? tr("L%1 data cache").arg(level)
                            : type == "Instruction" ? tr("L%1 instruction cache").arg(level)
                                                    : tr("L%1 cache").arg(level);
            rows << row(label, size);
        }
        if (const QString driver = readText(cpufreq + "scaling_driver"); !driver.isEmpty())
            rows << row(tr("Scaling driver"), driver);
        if (const QString governor = readText(cpufreq + "scaling_governor"); !governor.isEmpty())
            rows << row(tr("Governor"), governor);
        if (!microcode.isEmpty())
            rows << row(tr("Microcode"), microcode);
        cards << summaryCard("cpu", tr("Processor"), rows, tr("Model"));
    }

    // The machine and its board.
    {
        const QString dmi = sys + "/class/dmi/id/";
        QVariantList rows;
        auto add = [&](const QString &label, const QStringList &files) {
            QStringList parts;
            // Boards often leave the vendor's placeholder in fields they skip.
            static const QRegularExpression placeholder(
                "^(to be filled by o\\.?e\\.?m\\.?|default string|not applicable|none|o\\.?e\\.?m\\.?|"
                "system (product name|manufacturer|version)|123456789|0x0+)$",
                QRegularExpression::CaseInsensitiveOption);
            for (const QString &f : files)
                if (const QString v = readText(dmi + f);
                    !v.isEmpty() && !parts.contains(v) && !placeholder.match(v).hasMatch())
                    parts << v;
            if (!parts.isEmpty())
                rows << row(label, parts.join(' '));
        };
        add(tr("Manufacturer"), {"sys_vendor"});
        add(tr("Product"), {"product_name", "product_version"});
        add(tr("Motherboard"), {"board_vendor", "board_name"});
        add(tr("BIOS"), {"bios_vendor", "bios_version"});
        add(tr("BIOS date"), {"bios_date"});
        if (rows.isEmpty())
            rows << row(tr("Firmware"), tr("Not reported by this machine"));
        cards << summaryCard("system", tr("System"), rows, tr("Product"));
    }

    // Memory.
    {
        QHash<QString, double> info;
        QFile file(m_roots.proc + "/meminfo");
        if (file.open(QIODevice::ReadOnly | QIODevice::Text))
            for (const QString &line : QString::fromUtf8(file.readAll()).split('\n'))
                info.insert(line.section(':', 0, 0), line.section(':', 1).simplified().section(' ', 0, 0).toDouble());
        QVariantList rows;
        rows << row(tr("Installed"), dataSize(info.value("MemTotal") * 1024));
        rows << row(tr("Swap"), info.value("SwapTotal") > 0 ? dataSize(info.value("SwapTotal") * 1024) : tr("None"));
        cards << summaryCard("mem", tr("Memory"), rows, tr("Installed"));
    }

    // Graphics, one card each.
    for (const Gpu &gpu : gpus()) {
        QVariantList rows;
        rows << row(tr("Model"), gpu.name);
        if (!gpu.driver.isEmpty())
            rows << row(tr("Driver"), gpu.driver);
        rows << row(tr("PCI address"), QFileInfo(gpu.path).fileName());
        double vram = 0;
        if (readNumber(gpu.path + "/mem_info_vram_total", &vram))
            rows << row(tr("Video memory"), dataSize(vram));
        const QString power = readText(gpu.path + "/power/runtime_status");
        if (power == "suspended")
            rows << row(tr("Power state"), tr("Asleep"));
        else if (power == "active")
            rows << row(tr("Power state"), tr("Awake"));
        cards << summaryCard("gpu", tr("Graphics"), rows, tr("Model"));
    }

    // Storage: whole disks, not partitions, loops or RAM disks.
    {
        QVariantList rows;
        const QString block = sys + "/block";
        for (const QString &disk : QDir(block).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
            if (notADisk().match(disk).hasMatch())
                continue;
            const QString dir = block + "/" + disk + "/";
            double sectors = 0;
            if (!readNumber(dir + "size", &sectors) || sectors <= 0)
                continue;
            QString model = readText(dir + "device/model");
            if (model.isEmpty())
                model = readText(dir + "device/name");
            QString kind = disk.startsWith("nvme") ? "NVMe SSD"
                           : readText(dir + "queue/rotational") == "1" ? "HDD"
                                                                       : "SSD";
            if (readText(dir + "removable") == "1")
                kind = tr("Removable");
            QStringList parts;
            if (!model.isEmpty())
                parts << model;
            parts << dataSize(sectors * 512) << kind;
            rows << row(disk, parts.join(" · "));
        }
        if (rows.isEmpty())
            rows << row(tr("Disks"), tr("None found"));
        cards << summaryCard("disk", tr("Storage"), rows);
    }

    // Batteries, with how worn they are.
    {
        const QString supplies = sys + "/class/power_supply";
        for (const QString &name : QDir(supplies).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
            const QString dir = supplies + "/" + name + "/";
            if (readText(dir + "type") != "Battery")
                continue;
            QVariantList rows;
            const QString model = (readText(dir + "manufacturer") + " " + readText(dir + "model_name")).trimmed();
            if (!model.isEmpty())
                rows << row(tr("Model"), model);
            double design = 0, full = 0, cycles = 0;
            const bool energy = readNumber(dir + "energy_full_design", &design) && readNumber(dir + "energy_full", &full);
            if (energy) {
                rows << row(tr("Design capacity"), QLocale().toString(design / 1e6, 'f', 1) + " Wh");
                rows << row(tr("Full charge capacity"), QLocale().toString(full / 1e6, 'f', 1) + " Wh");
            } else {
                readNumber(dir + "charge_full_design", &design);
                readNumber(dir + "charge_full", &full);
            }
            if (design > 0 && full > 0)
                rows << row(tr("Health"), QLocale().toString(100.0 * full / design, 'f', 0) + " %");
            if (readNumber(dir + "cycle_count", &cycles) && cycles > 0)
                rows << row(tr("Charge cycles"), QLocale().toString(qRound(cycles)));
            cards << summaryCard("battery", tr("Battery"), rows, tr("Model"));
        }
    }

    // Operating system.
    {
        QString pretty;
        QFile file(m_roots.osRelease);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text))
            for (const QString &line : QString::fromUtf8(file.readAll()).split('\n'))
                if (line.startsWith("PRETTY_NAME="))
                    pretty = line.mid(12).remove('"');
        QVariantList rows;
        rows << row(tr("Distribution"), pretty.isEmpty() ? QSysInfo::prettyProductName() : pretty);
        rows << row(tr("Kernel"), QSysInfo::kernelVersion());
        rows << row(tr("Architecture"), QSysInfo::currentCpuArchitecture());
        cards << summaryCard("os", tr("Operating system"), rows, tr("Distribution"));
    }
    return cards;
}

QVariantList Hardware::sample() { return sample(m_clock.elapsed()); }

QVariantList Hardware::sample(qint64 msecs) {
    QVariantList out;
    sampleCpu(out);
    sampleMemory(out);
    sampleGpus(out);
    sampleDisks(out, msecs);
    sampleNetwork(out, msecs);
    sampleHwmon(out);
    sampleBatteries(out);
    return out;
}

void Hardware::sampleCpu(QVariantList &out) {
    const QString section = tr("Processor");
    const QHash<QString, CpuTimes> now = readCpuTimes();
    auto usage = [&](const QString &cpu, double *value) {
        if (!now.contains(cpu) || !m_lastCpu.contains(cpu))
            return false;
        const qint64 total = now[cpu].total - m_lastCpu[cpu].total;
        const qint64 idle = now[cpu].idle - m_lastCpu[cpu].idle;
        // A few ticks apart (the first sample, straight after start) the
        // share is noise, 0 % or 100 %, and would stick as the lowest or
        // highest; wait for a tenth of a second's worth.
        if (total < 10)
            return false;
        *value = qBound(0.0, 100.0 * double(total - idle) / double(total), 100.0);
        return true;
    };

    double total = 0;
    if (usage("cpu", &total))
        out << number("cpu/usage", section, tr("Total usage"), total, "%", 1);

    // Clocks per thread, and their average.
    const QString cpus = m_roots.sys + "/devices/system/cpu";
    const QStringList threads = numbered(cpus, "cpu");
    QList<QPair<int, double>> clocks;
    for (const QString &cpu : threads) {
        double khz = 0;
        if (readNumber(cpus + "/" + cpu + "/cpufreq/scaling_cur_freq", &khz))
            clocks << qMakePair(cpu.mid(3).toInt(), khz / 1000);
    }
    if (!clocks.isEmpty()) {
        double sum = 0;
        for (const auto &c : clocks)
            sum += c.second;
        out << number("cpu/clock", section, tr("Average clock"), sum / clocks.size(), "MHz", 0);
    }

    // The package's power from RAPL's energy counter, which recent kernels
    // keep root-only. Say so rather than leave the row out.
    const QString rapl = m_roots.sys + "/class/powercap/intel-rapl:0/";
    if (QFileInfo::exists(rapl + "energy_uj")) {
        double energy = 0;
        if (readNumber(rapl + "energy_uj", &energy)) {
            if (m_energyClock.isValid() && m_lastEnergy >= 0) {
                double delta = energy - m_lastEnergy;
                double range = 0;
                if (delta < 0 && readNumber(rapl + "max_energy_range_uj", &range))
                    delta += range;
                const double seconds = m_energyClock.nsecsElapsed() / 1e9;
                if (seconds > 0 && delta >= 0)
                    out << number("cpu/power", section, tr("Package power"), delta / 1e6 / seconds, "W", 1);
            }
            m_lastEnergy = energy;
            m_energyClock.start();
        } else {
            out << state("cpu/power", section, tr("Package power"), tr("Readable by root only"));
        }
    }

    for (const Chip &chip : chips(m_roots.sys))
        if (isCpuChip(chip.name))
            readChip(chip, section, out);

    for (const QString &cpu : threads) {
        double value = 0;
        if (usage(cpu, &value))
            out << number("cpu/usage" + cpu.mid(3), section, tr("Thread %1 usage").arg(cpu.mid(3)), value, "%", 1);
    }
    for (const auto &c : clocks)
        out << number("cpu/clock" + QString::number(c.first), section, tr("Thread %1 clock").arg(c.first), c.second,
                      "MHz", 0);
    m_lastCpu = now;
}

void Hardware::sampleMemory(QVariantList &out) {
    const QString section = tr("Memory");
    QHash<QString, double> info;
    QFile file(m_roots.proc + "/meminfo");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    for (const QString &line : QString::fromUtf8(file.readAll()).split('\n'))
        info.insert(line.section(':', 0, 0), line.section(':', 1).simplified().section(' ', 0, 0).toDouble());
    const double gib = 1024.0 * 1024.0; // meminfo counts KiB
    const double total = info.value("MemTotal");
    if (total <= 0)
        return;
    const double available = info.value("MemAvailable");
    out << number("mem/load", section, tr("Load"), 100.0 * (total - available) / total, "%", 1);
    out << number("mem/used", section, tr("Used"), (total - available) / gib, "GiB", 2);
    out << number("mem/available", section, tr("Available"), available / gib, "GiB", 2);
    if (const double swap = info.value("SwapTotal"); swap > 0)
        out << number("mem/swap", section, tr("Swap used"), (swap - info.value("SwapFree")) / gib, "GiB", 2);
}

void Hardware::sampleGpus(QVariantList &out) {
    const QList<Gpu> all = gpus();
    const QList<Chip> allChips = chips(m_roots.sys);

    // One nvidia-smi run covers every awake NVIDIA GPU, matched by PCI address.
    QHash<QString, QStringList> nvidia;
    bool askNvidia = false;
    for (const Gpu &gpu : all)
        askNvidia |= gpu.driver == "nvidia" && readText(gpu.path + "/power/runtime_status") != "suspended";
    bool nvidiaMissing = false;
    if (askNvidia) {
        QProcess smi;
        smi.start(m_roots.nvidiaSmi, {"--query-gpu=pci.bus_id,temperature.gpu,utilization.gpu,clocks.gr,clocks.mem,"
                                      "memory.used,power.draw,fan.speed",
                                      "--format=csv,noheader,nounits"});
        if (!smi.waitForStarted(2000)) {
            nvidiaMissing = true;
        } else if (smi.waitForFinished(3000) && smi.exitCode() == 0) {
            for (const QString &line : QString::fromUtf8(smi.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
                QStringList fields = line.split(',');
                for (QString &f : fields)
                    f = f.trimmed();
                // "00000000:01:00.0" from nvidia-smi, "0000:01:00.0" in sysfs.
                nvidia.insert(fields.value(0).toLower().right(7), fields);
            }
        } else {
            smi.kill();
            smi.waitForFinished(500);
        }
    }

    for (const Gpu &gpu : all) {
        const QString section = gpu.name;
        const QString key = "gpu:" + QFileInfo(gpu.path).fileName() + "/";
        // Reading a sleeping GPU wakes it, which costs power; show that it sleeps.
        if (readText(gpu.path + "/power/runtime_status") == "suspended") {
            out << state(key + "state", section, tr("State"), tr("Asleep"));
            continue;
        }

        if (gpu.driver == "nvidia") {
            if (nvidiaMissing) {
                out << state(key + "state", section, tr("State"), tr("Install nvidia-utils to read this GPU"));
                continue;
            }
            const QStringList f = nvidia.value(QFileInfo(gpu.path).fileName().toLower().right(7));
            auto add = [&](int field, const QString &name, const QString &label, const QString &unit, int decimals) {
                bool ok = false;
                const double v = f.value(field).toDouble(&ok);
                if (ok)
                    out << number(key + name, section, label, v, unit, decimals);
            };
            add(1, "temp", tr("Temperature"), "°C", 0);
            add(2, "load", tr("Load"), "%", 0);
            add(3, "clock", tr("Core clock"), "MHz", 0);
            add(4, "memclock", tr("Memory clock"), "MHz", 0);
            add(5, "vram", tr("Video memory used"), "MiB", 0);
            add(6, "power", tr("Power"), "W", 1);
            add(7, "fan", tr("Fan"), "%", 0);
        }

        double value = 0;
        if (readNumber(gpu.path + "/gpu_busy_percent", &value))
            out << number(key + "load", section, tr("Load"), value, "%", 0);
        if (readNumber(gpu.path + "/mem_info_vram_used", &value))
            out << number(key + "vram", section, tr("Video memory used"), value / 1024 / 1024, "MiB", 0);

        // Intel's clock is on the DRM card, not the PCI device.
        const QString drm = gpu.path + "/drm";
        for (const QString &card : numbered(drm, "card")) {
            const QString dir = drm + "/" + card + "/";
            if (readNumber(dir + "gt_act_freq_mhz", &value) || readNumber(dir + "gt_cur_freq_mhz", &value)
                || readNumber(gpu.path + "/tile0/gt0/freq0/act_freq", &value))
                out << number(key + "clock", section, tr("Core clock"), value, "MHz", 0);
            break;
        }

        // The GPU's own hwmon chip (amdgpu, nouveau, xe).
        for (const Chip &chip : allChips)
            if (chip.device == gpu.path)
                readChip(chip, section, out);
    }
}

void Hardware::sampleDisks(QVariantList &out, qint64 msecs) {
    const QHash<QString, Counters> now = readDiskCounters();
    const double seconds = (msecs - m_lastDiskTime) / 1000.0;
    const QList<Chip> allChips = chips(m_roots.sys);
    QHash<QString, int> taken;
    for (const Disk &disk : disks()) {
        QString section = disk.model;
        if (const int n = ++taken[section]; n > 1)
            section += " #" + QString::number(n);
        // The drive's temperature, from the chip on the same device.
        for (const Chip &chip : allChips)
            if (!disk.device.isEmpty() && chip.device == disk.device)
                readChip(chip, section, out);
        if (!now.contains(disk.name) || !m_lastDisk.contains(disk.name) || seconds <= 0)
            continue;
        const Counters a = m_lastDisk[disk.name], b = now[disk.name];
        const QString key = "disk:" + disk.name + "/";
        // A counter that went backwards was reset; skip it this once.
        if (b.in >= a.in)
            out << number(key + "read", section, tr("Read"), (b.in - a.in) / seconds / 1e6, "MB/s", 2);
        if (b.out >= a.out)
            out << number(key + "write", section, tr("Write"), (b.out - a.out) / seconds / 1e6, "MB/s", 2);
    }
    m_lastDisk = now;
    m_lastDiskTime = msecs;
}

void Hardware::sampleNetwork(QVariantList &out, qint64 msecs) {
    const QHash<QString, Counters> now = readNetworkCounters();
    const double seconds = (msecs - m_lastNetworkTime) / 1000.0;
    for (const QString &name : networkInterfaces()) {
        if (!now.contains(name) || !m_lastNetwork.contains(name) || seconds <= 0)
            continue;
        const Counters a = m_lastNetwork[name], b = now[name];
        const QString section = tr("Network: %1").arg(name);
        const QString key = "net:" + name + "/";
        if (b.in >= a.in)
            out << number(key + "down", section, tr("Download"), (b.in - a.in) / seconds / 1e6, "MB/s", 2);
        if (b.out >= a.out)
            out << number(key + "up", section, tr("Upload"), (b.out - a.out) / seconds / 1e6, "MB/s", 2);
    }
    m_lastNetwork = now;
    m_lastNetworkTime = msecs;
}

QString Hardware::hwmonSection(const QString &dir, const QString &name) const {
    if (name == "nvme" || name == "drivetemp") {
        const QString model = readText(dir + "/device/model");
        if (!model.isEmpty())
            return model;
        return name == "nvme" ? "NVMe" : tr("Drive");
    }
    if (name == "acpitz")
        return tr("ACPI thermal zone");
    if (name.startsWith("pch_"))
        return tr("Chipset");
    if (name.startsWith("iwlwifi") || name.startsWith("mt7") || name.startsWith("ath"))
        return tr("Wi-Fi");
    return name;
}

void Hardware::sampleHwmon(QVariantList &out) {
    // Chips already shown with their processor, GPU or drive.
    QSet<QString> shown;
    for (const Gpu &gpu : gpus())
        shown.insert(gpu.path);
    for (const Disk &disk : disks())
        if (!disk.device.isEmpty())
            shown.insert(disk.device);
    QHash<QString, int> taken;
    for (const Chip &chip : chips(m_roots.sys)) {
        if (isCpuChip(chip.name) || shown.contains(chip.device))
            continue;
        QString section = hwmonSection(chip.dir, chip.name);
        // Two drives of one model, or two thermal zones, each get a section.
        if (const int n = ++taken[section]; n > 1)
            section += " #" + QString::number(n);
        readChip(chip, section, out);
    }
}

void Hardware::sampleBatteries(QVariantList &out) {
    const QString supplies = m_roots.sys + "/class/power_supply";
    for (const QString &name : QDir(supplies).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        const QString dir = supplies + "/" + name + "/";
        if (readText(dir + "type") != "Battery")
            continue;
        const QString section = tr("Battery");
        const QString key = "battery:" + name + "/";
        const QString status = readText(dir + "status");
        const QHash<QString, QString> statuses = {{"Charging", tr("Charging")},
                                                  {"Discharging", tr("Discharging")},
                                                  {"Full", tr("Full")},
                                                  {"Not charging", tr("Not charging")}};
        if (!status.isEmpty())
            out << state(key + "status", section, tr("Status"), statuses.value(status, status));
        double value = 0, volts = 0, amps = 0;
        if (readNumber(dir + "capacity", &value))
            out << number(key + "charge", section, tr("Charge"), value, "%", 0);
        const bool haveVolts = readNumber(dir + "voltage_now", &volts);
        if (readNumber(dir + "power_now", &value))
            out << number(key + "power", section, tr("Power"), value / 1e6, "W", 1);
        else if (haveVolts && readNumber(dir + "current_now", &amps))
            out << number(key + "power", section, tr("Power"), volts * amps / 1e12, "W", 1);
        if (haveVolts)
            out << number(key + "voltage", section, tr("Voltage"), volts / 1e6, "V", 2);
    }
}

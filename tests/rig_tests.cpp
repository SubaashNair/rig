#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <unistd.h>

#include "backend.h"
#include "cli.h"
#include "hardware.h"
#include "historygraph.h"
#include "processes.h"
#include "processmodel.h"
#include "sensormodel.h"
#include "sensorsection.h"
#include "theme.h"
#include "translator.h"
#include "widgetsetup.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

// A scratch home with Omarchy set up and the widget installed, and the
// omarchy commands recorded instead of run.
struct WidgetHome {
    QTemporaryDir dir;
    WidgetSetup setup;
    QList<QStringList> commands;
    WidgetHome() {
        QDir(dir.path()).mkpath("home/.config/omarchy");
        QDir(dir.path()).mkpath("share/rig/widget");
        write(dir.path() + "/share/rig/widget/manifest.json", "{\"id\": \"noir.rig\"}\n");
        setup.home = dir.path() + "/home";
        setup.stateDir = dir.path() + "/state/rig";
        setup.widgetDir = dir.path() + "/share/rig/widget";
        setup.omarchyFound = true;
        setup.runOmarchy = [this](const QStringList &args) { commands << args; };
    }
};

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// How many items under this one have the name, as Repeater makes them.
int countItems(QQuickItem *from, const QString &name) {
    int n = 0;
    for (auto *child : from->childItems())
        n += (child->objectName() == name) + countItems(child, name);
    return n;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

bool link(const QString &target, const QString &path) { return QFile::link(target, path); }

QString procStat(qint64 busy, qint64 idle) {
    // Two threads, each half of the total.
    return QString("cpu  %1 0 0 %2 0 0 0 0 0 0\ncpu0 %3 0 0 %4 0 0 0 0 0 0\ncpu1 %3 0 0 %4 0 0 0 0 0 0\n")
        .arg(busy).arg(idle).arg(busy / 2).arg(idle / 2);
}

// One process's /proc/<pid>/stat line; the fields Rig reads are named.
QByteArray processStat(int pid, const QByteArray &name, qint64 flags, qint64 utime, qint64 stime, int threads,
                       qint64 started, qint64 rssPages) {
    return QString("%1 (%2) S 1 %1 %1 0 -1 %3 100 0 0 0 %4 %5 0 0 20 0 %6 0 %7 104857600 %8 0 0 0\n")
        .arg(pid).arg(QString::fromUtf8(name)).arg(flags).arg(utime).arg(stime).arg(threads).arg(started).arg(rssPages)
        .toUtf8();
}

// IDs above the kernel's largest, so nothing a test sends can reach a real process.
constexpr int editorPid = 9000001;
constexpr int kernelPid = 9000002;

// A small machine in a temp directory: a CPU with a coretemp chip, an NVMe
// drive, 16 GiB of memory, an NVIDIA GPU that is asleep, a network card, and
// two processes, one of them a kernel thread.
HardwareRoots fakeMachine(const QString &root) {
    QDir dir(root);
    const QString sys = root + "/sys", proc = root + "/proc";
    for (const char *path : {"sys/class/hwmon", "sys/class/drm", "sys/devices/hwmon0", "sys/devices/hwmon1",
                             "sys/devices/nvme0", "sys/devices/pci/0000:01:00.0/power", "sys/bus/nvidia",
                             "sys/devices/system/cpu/cpu0/cpufreq", "sys/devices/system/cpu/cpu1/cpufreq",
                             "sys/class/dmi/id", "proc"})
        dir.mkpath(path);
    write(sys + "/devices/hwmon0/name", "coretemp\n");
    write(sys + "/devices/hwmon0/temp1_input", "45000\n");
    write(sys + "/devices/hwmon0/temp1_label", "Package id 0\n");
    write(sys + "/devices/hwmon0/temp2_input", "93000\n");
    write(sys + "/devices/hwmon0/temp2_label", "Core 0\n");
    link(sys + "/devices/hwmon0", sys + "/class/hwmon/hwmon0");
    write(sys + "/devices/hwmon1/name", "nvme\n");
    write(sys + "/devices/hwmon1/temp1_input", "38850\n");
    write(sys + "/devices/hwmon1/temp1_label", "Composite\n");
    write(sys + "/devices/nvme0/model", "Fake SSD 1TB   \n");
    link(sys + "/devices/nvme0", sys + "/devices/hwmon1/device");
    link(sys + "/devices/hwmon1", sys + "/class/hwmon/hwmon1");

    const QString gpu = sys + "/devices/pci/0000:01:00.0";
    write(gpu + "/vendor", "0x10de\n");
    write(gpu + "/device", "0x1c8c\n");
    write(gpu + "/power/runtime_status", "suspended\n");
    link(sys + "/bus/nvidia", gpu + "/driver");
    dir.mkpath("sys/devices/pci/0000:01:00.0/drm/card1");
    link(gpu + "/drm/card1", sys + "/class/drm/card1");
    link(gpu, gpu + "/drm/card1/device");

    write(sys + "/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "2800000\n");
    write(sys + "/devices/system/cpu/cpu1/cpufreq/scaling_cur_freq", "3200000\n");
    write(sys + "/class/dmi/id/sys_vendor", "Example Computers\n");
    write(sys + "/class/dmi/id/product_name", "Model 7\n");
    write(sys + "/class/dmi/id/product_version", "To be filled by O.E.M.\n");

    write(proc + "/cpuinfo", "processor\t: 0\nmodel name\t: Example CPU 9000\nphysical id\t: 0\ncore id\t\t: 0\n\n"
                             "processor\t: 1\nmodel name\t: Example CPU 9000\nphysical id\t: 0\ncore id\t\t: 0\n");
    write(proc + "/meminfo", "MemTotal:       16777216 kB\nMemFree:         1000000 kB\n"
                             "MemAvailable:    4194304 kB\nSwapTotal:             0 kB\nSwapFree:              0 kB\n");
    write(proc + "/stat", procStat(1000, 9000).toUtf8());
    write(root + "/pci.ids", "# comment\n10de  NVIDIA Corporation\n\t1c8b  GP107M\n"
                             "\t1c8c  GP107M [GeForce GTX 1050 Ti Mobile]\n\t\t1234 5678  Subsystem\n"
                             "10df  Emulex Corporation\n");
    write(root + "/os-release", "NAME=Example\nPRETTY_NAME=\"Example Linux\"\n");

    // The drive behind the nvme chip, and its I/O counters.
    dir.mkpath("sys/block/nvme0n1");
    write(sys + "/block/nvme0n1/size", "2000000\n");
    link(sys + "/devices/nvme0", sys + "/block/nvme0n1/device");
    write(proc + "/diskstats", "259 0 nvme0n1 10 0 2000 5 20 0 4000 9 0 0 0 0 0 0 0 0 0\n"
                               "  7 0 loop0 1 0 8 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n");
    // A connected card, and loopback, which isn't one.
    dir.mkpath("sys/class/net/eth0");
    dir.mkpath("sys/class/net/lo");
    dir.mkpath("sys/devices/pci/0000:02:00.0");
    link(sys + "/devices/pci/0000:02:00.0", sys + "/class/net/eth0/device");
    write(sys + "/class/net/eth0/operstate", "up\n");
    write(sys + "/class/net/lo/operstate", "unknown\n");
    dir.mkpath("proc/net");
    write(proc + "/net/dev", "Inter-|   Receive |  Transmit\n face |bytes packets|bytes\n"
                             "    lo: 5000 10 0 0 0 0 0 0 5000 10 0 0 0 0 0 0\n"
                             "  eth0: 1000000 10 0 0 0 0 0 0 500000 10 0 0 0 0 0 0\n");

    // An editor, and a kernel thread the list leaves out.
    dir.mkpath("proc/" + QString::number(editorPid));
    write(proc + "/" + QString::number(editorPid) + "/stat", processStat(editorPid, "editor", 0, 250, 50, 3, 12345, 2560));
    write(proc + "/" + QString::number(editorPid) + "/cmdline", QByteArray("/usr/bin/editor\0notes.txt\0", 26));
    dir.mkpath("proc/" + QString::number(kernelPid));
    write(proc + "/" + QString::number(kernelPid) + "/stat", processStat(kernelPid, "kworker/0:1", 0x00200000, 0, 0, 1, 5, 0));

    HardwareRoots roots;
    roots.sys = sys;
    roots.proc = proc;
    roots.osRelease = root + "/os-release";
    roots.pciIds = root + "/pci.ids";
    roots.nvidiaSmi = root + "/no-nvidia-smi";
    return roots;
}

QVariantMap reading(const QVariantList &sample, const QString &key) {
    for (const QVariant &r : sample)
        if (r.toMap().value("key").toString() == key)
            return r.toMap();
    return {};
}

QVariantMap card(const QVariantList &summary, const QString &title) {
    for (const QVariant &c : summary)
        if (c.toMap().value("title").toString() == title)
            return c.toMap();
    return {};
}

QString cardValue(const QVariantMap &card, const QString &label) {
    for (const QVariant &r : card.value("rows").toList())
        if (r.toMap().value("label").toString() == label)
            return r.toMap().value("value").toString();
    return {};
}

} // namespace

class RigTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Material");
        registerQmlTypes();
    }

    void hardwareReadsTheSensors() {
        QTemporaryDir dir;
        const HardwareRoots roots = fakeMachine(dir.path());
        Hardware hardware(roots);
        // 1000 more busy and 3000 more idle jiffies since the first reading.
        QVERIFY(write(roots.proc + "/stat", procStat(2000, 12000).toUtf8()));
        const QVariantList sample = hardware.sample();

        QCOMPARE(reading(sample, "cpu/usage").value("value").toDouble(), 25.0);
        QCOMPARE(reading(sample, "cpu/usage1").value("label").toString(), QString("Thread 1 usage"));
        QCOMPARE(reading(sample, "cpu/clock").value("value").toDouble(), 3000.0);
        QCOMPARE(reading(sample, "cpu/clock1").value("unit").toString(), QString("MHz"));

        // The CPU's own chip joins the processor's section.
        const QVariantMap package = reading(sample, "hwmon:hwmon0/temp1");
        QCOMPARE(package.value("section").toString(), QString("Processor"));
        QCOMPARE(package.value("label").toString(), QString("Package id 0"));
        QCOMPARE(package.value("value").toDouble(), 45.0);

        // A drive is named by its model.
        const QVariantMap drive = reading(sample, "hwmon:hwmon1/temp1");
        QCOMPARE(drive.value("section").toString(), QString("Fake SSD 1TB"));
        QCOMPARE(drive.value("value").toDouble(), 38.85);

        QCOMPARE(reading(sample, "mem/load").value("value").toDouble(), 75.0);
        QCOMPARE(reading(sample, "mem/used").value("value").toDouble(), 12.0);
        QVERIFY(reading(sample, "mem/swap").isEmpty());

        // A sleeping GPU isn't woken to be read, so nvidia-smi isn't needed.
        const QVariantMap gpu = reading(sample, "gpu:0000:01:00.0/state");
        QCOMPARE(gpu.value("section").toString(), QString("NVIDIA GeForce GTX 1050 Ti Mobile"));
        QCOMPARE(gpu.value("text").toString(), QString("Asleep"));

        // Sections stay together: the processor's rows all come first.
        QStringList sections;
        for (const QVariant &r : sample)
            if (sections.isEmpty() || sections.last() != r.toMap().value("section").toString())
                sections << r.toMap().value("section").toString();
        QCOMPARE(sections.removeDuplicates(), 0);
        QCOMPARE(sections.first(), QString("Processor"));
    }

    void hardwareSaysWhenAnAwakeNvidiaCantBeRead() {
        QTemporaryDir dir;
        const HardwareRoots roots = fakeMachine(dir.path());
        QVERIFY(write(roots.sys + "/devices/pci/0000:01:00.0/power/runtime_status", "active\n"));
        Hardware hardware(roots);
        QCOMPARE(reading(hardware.sample(), "gpu:0000:01:00.0/state").value("text").toString(),
                 QString("Install nvidia-utils to read this GPU"));
    }

    void hardwareReadsAnAwakeNvidia() {
        QTemporaryDir dir;
        HardwareRoots roots = fakeMachine(dir.path());
        QVERIFY(write(roots.sys + "/devices/pci/0000:01:00.0/power/runtime_status", "active\n"));
        roots.nvidiaSmi = dir.filePath("nvidia-smi");
        QVERIFY(write(roots.nvidiaSmi, "#!/bin/sh\necho '00000000:01:00.0, 61, 37, 1392, 3504, 812, [N/A], [N/A]'\n"));
        QFile::setPermissions(roots.nvidiaSmi, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        Hardware hardware(roots);
        const QVariantList sample = hardware.sample();
        QCOMPARE(reading(sample, "gpu:0000:01:00.0/temp").value("value").toDouble(), 61.0);
        QCOMPARE(reading(sample, "gpu:0000:01:00.0/load").value("value").toDouble(), 37.0);
        QCOMPARE(reading(sample, "gpu:0000:01:00.0/vram").value("value").toDouble(), 812.0);
        // What the driver can't say is left out, not shown as zero.
        QVERIFY(reading(sample, "gpu:0000:01:00.0/power").isEmpty());
        QVERIFY(reading(sample, "gpu:0000:01:00.0/state").isEmpty());
    }

    void hardwareSummarizesTheMachine() {
        QTemporaryDir dir;
        Hardware hardware(fakeMachine(dir.path()));
        const QVariantList summary = hardware.summary();
        const QVariantMap cpu = card(summary, "Processor");
        QCOMPARE(cardValue(cpu, "Model"), QString("Example CPU 9000"));
        QCOMPARE(cardValue(cpu, "Cores"), QString("1"));
        QCOMPARE(cardValue(cpu, "Threads"), QString("2"));
        QCOMPARE(cardValue(card(summary, "System"), "Product"), QString("Model 7"));
        QCOMPARE(cardValue(card(summary, "Memory"), "Swap"), QString("None"));
        QCOMPARE(cardValue(card(summary, "Graphics"), "Model"), QString("NVIDIA GeForce GTX 1050 Ti Mobile"));
        QCOMPARE(cardValue(card(summary, "Graphics"), "Power state"), QString("Asleep"));
        QCOMPARE(cardValue(card(summary, "Operating system"), "Distribution"), QString("Example Linux"));
        // Each card names its part and leads with what the part is.
        QCOMPARE(card(summary, "Graphics").value("kind").toString(), QString("gpu"));
        QCOMPARE(card(summary, "Graphics").value("headline").toString(), QString("NVIDIA GeForce GTX 1050 Ti Mobile"));
        QCOMPARE(card(summary, "Graphics").value("headlineLabel").toString(), QString("Model"));
        QCOMPARE(card(summary, "Operating system").value("kind").toString(), QString("os"));
    }

    void sensorModelKeepsLowestHighestAndAverage() {
        SensorModel model;
        auto temp = [](double v) {
            return QVariantList{QVariantMap{{"key", "t"}, {"section", "S"}, {"label", "T"}, {"value", v},
                                            {"unit", "°C"}, {"decimals", 1}}};
        };
        model.update(temp(50));
        model.update(temp(70));
        model.update(temp(60));
        const QModelIndex row = model.index(0);
        QCOMPARE(model.data(row, SensorModel::CurrentRole).toDouble(), 60.0);
        QCOMPARE(model.data(row, SensorModel::MinimumRole).toDouble(), 50.0);
        QCOMPARE(model.data(row, SensorModel::MaximumRole).toDouble(), 70.0);
        QCOMPARE(model.data(row, SensorModel::AverageRole).toDouble(), 60.0);

        // A sensor appearing rebuilds the rows but keeps what the others saw.
        QVariantList more = temp(65);
        more << QVariantMap{{"key", "g"}, {"section", "GPU"}, {"label", "State"}, {"text", "Asleep"}};
        model.update(more);
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.data(model.index(0), SensorModel::MaximumRole).toDouble(), 70.0);
        QCOMPARE(model.data(model.index(1), SensorModel::HasValueRole).toBool(), false);

        model.resetStatistics();
        QCOMPARE(model.data(model.index(0), SensorModel::MinimumRole).toDouble(), 65.0);
        QCOMPARE(model.data(model.index(0), SensorModel::MaximumRole).toDouble(), 65.0);
        model.update(temp(55));
        QCOMPARE(model.data(model.index(0), SensorModel::AverageRole).toDouble(), 60.0);
    }

    void sensorSectionsSplitTheSensorsByPart() {
        SensorModel model;
        auto sample = [](double core, double load) {
            return QVariantList{
                QVariantMap{{"key", "cpu/usage"}, {"section", "Processor"}, {"label", "Total usage"},
                            {"value", load}, {"unit", "%"}, {"decimals", 1}},
                QVariantMap{{"key", "hwmon:hwmon1/temp1"}, {"section", "Processor"}, {"label", "Core 0"},
                            {"value", core}, {"unit", "°C"}, {"decimals", 1}},
                QVariantMap{{"key", "hwmon:hwmon4/temp1"}, {"section", "Drive"}, {"label", "Composite"},
                            {"value", 40.0}, {"unit", "°C"}, {"decimals", 1}},
                QVariantMap{{"key", "disk:sda/read"}, {"section", "Drive"}, {"label", "Read"},
                            {"value", 1.5}, {"unit", "MB/s"}, {"decimals", 2}},
                QVariantMap{{"key", "mem/load"}, {"section", "Memory"}, {"label", "Load"},
                            {"value", 30.0}, {"unit", "%"}, {"decimals", 1}}};
        };
        model.update(sample(60, 10));

        // The sections in order, each with the part it reads; a drive is a
        // drive even though its temperature comes first, from hwmon.
        const QVariantList sections = model.sections();
        QCOMPARE(sections.size(), 3);
        QCOMPARE(sections[0].toMap().value("kind").toString(), QString("cpu"));
        QCOMPARE(sections[1].toMap().value("title").toString(), QString("Drive"));
        QCOMPARE(sections[1].toMap().value("kind").toString(), QString("disk"));
        QCOMPARE(sections[2].toMap().value("kind").toString(), QString("mem"));

        SensorSection processor;
        processor.setSource(&model);
        processor.setSection("Processor");
        QCOMPARE(processor.count(), 2);
        QCOMPARE(processor.hottest(), 60.0);

        // A new sample updates the section in place.
        model.update(sample(75, 20));
        QCOMPARE(processor.count(), 2);
        QCOMPARE(processor.hottest(), 75.0);
        QCOMPARE(processor.index(0, 0).data(SensorModel::CurrentRole).toDouble(), 20.0);

        SensorSection memory;
        memory.setSource(&model);
        memory.setSection("Memory");
        QCOMPARE(memory.count(), 1);
        QVERIFY(std::isnan(memory.hottest()));
    }

    void sensorModelKeepsHalfAnHourOfHistory() {
        SensorModel model;
        auto sample = [](double t) {
            return QVariantList{
                QVariantMap{{"key", "t"}, {"section", "S"}, {"label", "T"}, {"value", t}, {"unit", "°C"}, {"decimals", 1}},
                QVariantMap{{"key", "u"}, {"section", "S"}, {"label", "U"}, {"value", 5}, {"unit", "%"}, {"decimals", 1}},
                QVariantMap{{"key", "g"}, {"section", "G"}, {"label", "State"}, {"text", "Asleep"}}};
        };
        QSignalSpy sampled(&model, &SensorModel::sampled);
        model.update(sample(40), 0);
        model.update(sample(41), 1000);
        QCOMPARE(sampled.count(), 2);
        QCOMPARE(model.history("t")->size(), 2);
        QCOMPARE(model.history("t")->last(), QPointF(1000, 41));
        QVERIFY(!model.history("g"));
        QVERIFY(!model.history("nothing"));

        // Temperatures and rates are graphed; a percentage isn't.
        QCOMPARE(model.graphed().size(), 1);
        QCOMPARE(model.graphed().first().toMap().value("key").toString(), QString("t"));

        model.update(sample(50), SensorModel::keep + 500);
        QCOMPARE(model.history("t")->size(), 2);
        QCOMPARE(model.history("t")->first().x(), 1000.0);
        QCOMPARE(model.latest(), SensorModel::keep + 500);
    }

    void graphShowsTheSpanInView() {
        SensorModel model;
        auto temp = [](double v) {
            return QVariantList{QVariantMap{{"key", "t"}, {"section", "S"}, {"label", "T"}, {"value", v},
                                            {"unit", "°C"}, {"decimals", 1}}};
        };
        model.update(temp(90), 0);
        for (int i = 1; i <= 120; ++i)
            model.update(temp(50 + i % 10), 60000 + i * 1000);

        HistoryGraph graph;
        graph.setSource(&model);
        graph.setKey("t");
        graph.setSpan(60);
        QVERIFY(graph.hasData());
        QCOMPARE(graph.current(), 50.0);
        QCOMPARE(graph.lowest(), 50.0);
        QCOMPARE(graph.highest(), 59.0);

        // Five minutes reaches back to the 90 before the gap.
        graph.setSpan(300);
        QCOMPARE(graph.highest(), 90.0);

        // A new sample moves the graph along by itself.
        model.update(temp(70), 182000);
        QCOMPARE(graph.current(), 70.0);

        graph.setKey("missing");
        QVERIFY(!graph.hasData());
    }

    void hardwareMeasuresDiskAndNetworkRates() {
        QTemporaryDir dir;
        const HardwareRoots roots = fakeMachine(dir.path());
        Hardware hardware(roots);
        // Two seconds later: 4 MB more read, 2 MB written, 3 MB down, 1 MB up.
        QVERIFY(write(roots.proc + "/diskstats", "259 0 nvme0n1 10 0 9812.5 5 20 0 7906.25 9 0 0 0 0 0 0 0 0 0\n"));
        QVERIFY(write(roots.proc + "/net/dev", "  eth0: 4000000 10 0 0 0 0 0 0 1500000 10 0 0 0 0 0 0\n"));
        const QVariantList sample = hardware.sample(2000);

        const QVariantMap read = reading(sample, "disk:nvme0n1/read");
        QCOMPARE(read.value("section").toString(), QString("Fake SSD 1TB"));
        QCOMPARE(read.value("unit").toString(), QString("MB/s"));
        QCOMPARE(read.value("value").toDouble(), 2.0);
        QCOMPARE(reading(sample, "disk:nvme0n1/write").value("value").toDouble(), 1.0);
        QCOMPARE(reading(sample, "net:eth0/down").value("value").toDouble(), 1.5);
        QCOMPARE(reading(sample, "net:eth0/up").value("value").toDouble(), 0.5);
        QCOMPARE(reading(sample, "net:eth0/down").value("section").toString(), QString("Network: eth0"));
        QVERIFY(reading(sample, "net:lo/down").isEmpty());
        QVERIFY(reading(sample, "disk:loop0/read").isEmpty());

        // The drive's temperature and traffic share its section.
        QCOMPARE(reading(sample, "hwmon:hwmon1/temp1").value("section").toString(), QString("Fake SSD 1TB"));
        QStringList sections;
        for (const QVariant &r : sample)
            if (sections.isEmpty() || sections.last() != r.toMap().value("section").toString())
                sections << r.toMap().value("section").toString();
        QCOMPARE(sections.removeDuplicates(), 0);

        // A counter that went backwards was reset, and is skipped once.
        QVERIFY(write(roots.proc + "/net/dev", "  eth0: 10 10 0 0 0 0 0 0 1500000 10 0 0 0 0 0 0\n"));
        const QVariantList after = hardware.sample(3000);
        QVERIFY(reading(after, "net:eth0/down").isEmpty());
        QCOMPARE(reading(after, "net:eth0/up").value("value").toDouble(), 0.0);
    }

    void processesListProgramsNotKernelThreads() {
        QTemporaryDir dir;
        const HardwareRoots roots = fakeMachine(dir.path());
        Processes processes(roots.proc);
        QVariantList first = processes.sample(0);
        QCOMPARE(first.size(), 1);
        QVariantMap editor = first.first().toMap();
        QCOMPARE(editor.value("pid").toInt(), editorPid);
        QCOMPARE(editor.value("name").toString(), QString("editor"));
        QCOMPARE(editor.value("command").toString(), QString("/usr/bin/editor notes.txt"));
        QCOMPARE(editor.value("threads").toInt(), 3);
        QCOMPARE(editor.value("started").toLongLong(), 12345);
        QCOMPARE(editor.value("memory").toDouble(), 2560.0 * double(sysconf(_SC_PAGESIZE)));
        QCOMPARE(editor.value("cpu").toDouble(), 0.0);

        // A second later it ran a further 100 ticks, on a machine of two threads.
        QVERIFY(write(roots.proc + "/" + QString::number(editorPid) + "/stat",
                      processStat(editorPid, "editor", 0, 330, 70, 3, 12345, 2560)));
        editor = processes.sample(1000).first().toMap();
        QCOMPARE(editor.value("cpu").toDouble(), 100.0 * 100 / double(sysconf(_SC_CLK_TCK)) / 2);

        // After a reset, the share starts over rather than averaging the gap.
        processes.reset();
        QCOMPARE(processes.sample(60000).first().toMap().value("cpu").toDouble(), 0.0);
    }

    void endingAProcessChecksItIsTheSameOne() {
        QTemporaryDir dir;
        const HardwareRoots roots = fakeMachine(dir.path());
        using R = Processes::EndResult;
        QCOMPARE(Processes::end(roots.proc, 1, 0, false), R::Refused);
        QCOMPARE(Processes::end(roots.proc, 0, 0, false), R::Refused);
        QCOMPARE(Processes::end(roots.proc, -1, 0, true), R::Refused);
        // Started at another time: its ID went to someone else.
        QCOMPARE(Processes::end(roots.proc, editorPid, 99, false), R::Replaced);
        QCOMPARE(Processes::end(roots.proc, 9000003, 0, false), R::Gone);
        // The right one, but no such process really runs: it has gone.
        QCOMPARE(Processes::end(roots.proc, editorPid, 12345, false), R::Gone);
    }

    void processModelRatesUsage() {
        // Light in green, moderate in yellow, heavy in red, at the edges.
        QCOMPARE(ProcessModel::cpuLevel(4.9), 0);
        QCOMPARE(ProcessModel::cpuLevel(5), 1);
        QCOMPARE(ProcessModel::cpuLevel(25), 2);
        QCOMPARE(ProcessModel::memoryLevel(1.9), 0);
        QCOMPARE(ProcessModel::memoryLevel(2), 1);
        QCOMPARE(ProcessModel::memoryLevel(10), 2);

        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/meminfo", "MemTotal:        1000000 kB\nMemFree:          500000 kB\n"));
        QCOMPARE(Processes::memoryTotal(dir.path()), 1024e6);
        QCOMPARE(Processes::memoryTotal(dir.path() + "/missing"), 0.0);

        ProcessModel model;
        auto process = [](int pid, double cpu, double memory) {
            return QVariantMap{{"pid", pid}, {"name", "p"},      {"user", "ada"}, {"command", "/bin/p"},
                               {"cpu", cpu}, {"memory", memory}, {"threads", 1},  {"started", pid}};
        };
        // Without the installed memory, a share can't be told.
        model.update({process(1, 30, 512e6)});
        QCOMPARE(model.index(0).data(ProcessModel::MemoryShareRole).toDouble(), -1.0);
        QCOMPARE(model.index(0).data(ProcessModel::MemoryLevelRole).toInt(), 0);

        model.setMemoryTotal(1024e6);
        model.update({process(1, 30, 512e6), process(2, 6, 51.2e6), process(3, 0.1, 1e6)});
        QCOMPARE(model.index(0).data(ProcessModel::CpuLevelRole).toInt(), 2);
        QCOMPARE(model.index(0).data(ProcessModel::MemoryShareRole).toDouble(), 50.0);
        QCOMPARE(model.index(0).data(ProcessModel::MemoryLevelRole).toInt(), 2);
        QCOMPARE(model.index(1).data(ProcessModel::CpuLevelRole).toInt(), 1);
        QCOMPARE(model.index(1).data(ProcessModel::MemoryLevelRole).toInt(), 1);
        QCOMPARE(model.index(2).data(ProcessModel::CpuLevelRole).toInt(), 0);
        QCOMPARE(model.index(2).data(ProcessModel::MemoryLevelRole).toInt(), 0);
    }

    void processModelFiltersAndSorts() {
        ProcessModel model;
        auto process = [](int pid, const QString &name, const QString &user, double cpu, double memory) {
            return QVariantMap{{"pid", pid},   {"name", name},     {"user", user},    {"command", "/bin/" + name},
                               {"cpu", cpu},   {"memory", memory}, {"threads", 1},    {"started", pid * 10}};
        };
        model.update({process(30, "zsh", "ada", 0.5, 4e6), process(10, "Firefox", "ada", 12, 9e8),
                      process(20, "sshd", "root", 0, 6e6)});
        QCOMPARE(model.count(), 3);
        QCOMPARE(model.get(0).value("name").toString(), QString("Firefox"));
        QCOMPARE(model.rowOf(20), 2);

        model.setSortBy("memory");
        QCOMPARE(model.rowOf(20), 1);
        model.setSortBy("name");
        QCOMPARE(model.get(0).value("name").toString(), QString("Firefox"));
        QCOMPARE(model.get(2).value("name").toString(), QString("zsh"));
        model.setSortBy("nonsense");
        QCOMPARE(model.sortBy(), QString("name"));

        model.setFilter("ROOT");
        QCOMPARE(model.count(), 1);
        QCOMPARE(model.total(), 3);
        model.setFilter("30");
        QCOMPARE(model.get(0).value("pid").toInt(), 30);
        model.setFilter("bin/fire");
        QCOMPARE(model.count(), 1);
        model.setFilter("");
        QCOMPARE(model.count(), 3);
        QCOMPARE(model.rowOf(99), -1);
        QVERIFY(model.get(7).isEmpty());
    }

    void processesArePlacedByTheirUnit() {
        auto place = [](const QString &cgroup, uint uid = 1000) {
            const Processes::Placement p = Processes::place(cgroup, uid);
            return p.category + "|" + p.unit;
        };
        const QString user = "/user.slice/user-1000.slice/user@1000.service/";
        // Apps the launcher started, by their app ID, whatever the scope's
        // random part or the desktop that launched them.
        QCOMPARE(place(user + "app.slice/app-com.google.Chrome-2019.scope"), QString("apps|com.google.Chrome"));
        QCOMPARE(place(user + "app.slice/app-graphical.slice/app-Hyprland-org.gnome.Papers@5f2a9c1d.scope"),
                 QString("apps|org.gnome.Papers"));
        QCOMPARE(place(user + "app.slice/app-Hyprland-firefox-78e53a94.service"), QString("apps|firefox"));
        // What runs in a terminal is the user's command-line work.
        QCOMPARE(place(user + "app.slice/app-ghostty-surface-transient-21106.scope"),
                 QString("terminals|ghostty-surface-transient"));
        QCOMPARE(place(user + "app.slice/app-Hyprland-xdg\\x2dterminal\\x2dexec-ec04b1e9.scope"),
                 QString("terminals|xdg-terminal-exec"));
        // Omarchy's helpers belong to the desktop, unescaped.
        QCOMPARE(place(user + "app.slice/app-graphical.slice/app-Hyprland-omarchy\\x2ddrive\\x2dautomount-546b7068.scope"),
                 QString("desktop|omarchy-drive-automount"));
        // The user's own services run in the background, by name.
        QCOMPARE(place(user + "app.slice/superwhisper.service"), QString("background|superwhisper"));
        QCOMPARE(place(user + "session.slice/wayland-wm@hyprland.desktop.service"), QString("desktop|"));
        QCOMPARE(place("/user.slice/user-1000.slice/session-2.scope", 0), QString("desktop|"));
        QCOMPARE(place(user + "init.scope"), QString("desktop|"));
        // The machine's services, by their unit.
        QCOMPARE(place("/system.slice/NetworkManager.service", 0), QString("system|NetworkManager"));
        QCOMPARE(place("/system.slice/system-getty.slice/getty@tty1.service", 0), QString("system|getty"));
        QCOMPARE(place("/system.slice/systemd-udevd.service/udev", 0), QString("system|systemd-udevd"));
        QCOMPARE(place("/init.scope", 0), QString("system|"));
        QCOMPARE(place("/", 0), QString("system|"));
        // Without systemd, by who runs it.
        QCOMPARE(place("", 0), QString("system|"));
        QCOMPARE(place("", 1000), QString("apps|"));
    }

    void processesAreGroupedByAppAndService() {
        QTemporaryDir dir;
        const HardwareRoots roots = fakeMachine(dir.path());
        const QString editor = roots.proc + "/" + QString::number(editorPid);
        QVERIFY(write(editor + "/cgroup",
                      "0::/user.slice/user-1000.slice/user@1000.service/app.slice/app-Hyprland-org.example.Editor@1a2b3c4d.scope\n"));
        QVERIFY(QDir(dir.path()).mkpath("applications"));
        QVERIFY(write(dir.path() + "/applications/org.example.Editor.desktop",
                      "[Desktop Entry]\nType=Application\nName=Example Editor\nExec=editor\n\n[Desktop Action new]\nName=New\n"));

        Processes processes(roots.proc);
        processes.setApplicationDirs({dir.path() + "/missing", dir.path() + "/applications"});
        QVariantMap sampled = processes.sample(0).first().toMap();
        QCOMPARE(sampled.value("category").toString(), QString("apps"));
        QCOMPARE(sampled.value("group").toString(), QString("Example Editor"));

        // Without a desktop entry, an app goes by the program's name; a
        // service by its unit.
        processes.setApplicationDirs({});
        QCOMPARE(processes.sample(1).first().toMap().value("group").toString(), QString("editor"));
        QVERIFY(write(editor + "/cgroup", "0::/user.slice/user-1000.slice/user@1000.service/app.slice/notes-sync.service\n"));
        sampled = processes.sample(2).first().toMap();
        QCOMPARE(sampled.value("category").toString(), QString("background"));
        QCOMPARE(sampled.value("group").toString(), QString("notes-sync"));
    }

    void processModelSummarizesAndNarrowsByCategory() {
        ProcessModel model;
        model.setMemoryTotal(1000e6);
        auto process = [](int pid, const QString &category, const QString &group, double cpu, double memory) {
            return QVariantMap{{"pid", pid},   {"name", group},       {"user", "ada"},  {"command", "/bin/" + group},
                               {"cpu", cpu},   {"memory", memory},    {"threads", 1},   {"started", pid},
                               {"category", category}, {"group", group}};
        };
        model.update({process(1, "apps", "Browser", 20, 300e6), process(2, "apps", "Browser", 10, 200e6),
                      process(3, "apps", "Editor", 1, 50e6), process(4, "system", "NetworkManager", 0, 20e6),
                      process(5, "terminals", "bash", 0, 10e6), process(6, "terminals", "node", 6, 20e6),
                      process(7, "apps", "Chat", 0, 100e6), process(8, "apps", "Music", 0, 1e6)});

        // Every category in a fixed order, the empty ones too.
        const QVariantList categories = model.categories();
        QStringList keys;
        for (const QVariant &c : categories)
            keys << c.toMap().value("key").toString();
        QCOMPARE(keys, QStringList({"apps", "terminals", "background", "desktop", "system"}));

        const QVariantMap apps = categories[0].toMap();
        QCOMPARE(apps.value("count").toInt(), 5);
        QCOMPARE(apps.value("cpu").toDouble(), 31.0);
        QCOMPARE(apps.value("memory").toDouble(), 651e6);
        QCOMPARE(apps.value("share").toDouble(), 651.0 / 701.0);
        QCOMPARE(apps.value("cpuLevel").toInt(), 2);
        QCOMPARE(apps.value("memoryLevel").toInt(), 2);
        // Its three biggest, by memory.
        const QVariantList top = apps.value("groups").toList();
        QCOMPARE(top.size(), 3);
        QCOMPARE(top[0].toMap().value("name").toString(), QString("Browser"));
        QCOMPARE(top[0].toMap().value("count").toInt(), 2);
        QCOMPARE(top[0].toMap().value("memory").toDouble(), 500e6);
        QCOMPARE(top[1].toMap().value("name").toString(), QString("Chat"));
        QCOMPARE(top[2].toMap().value("name").toString(), QString("Editor"));
        QCOMPARE(categories[2].toMap().value("count").toInt(), 0);
        QCOMPARE(categories[2].toMap().value("share").toDouble(), 0.0);

        // Narrowed to a category, then to a group in it.
        QSignalSpy categorySpy(&model, &ProcessModel::categoryChanged);
        QSignalSpy groupSpy(&model, &ProcessModel::groupChanged);
        model.setCategory("terminals");
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.get(0).value("name").toString(), QString("node"));
        model.narrow("apps", "Browser");
        QCOMPARE(model.count(), 2);
        QCOMPARE(model.group(), QString("Browser"));
        // The text filter works within it, and the summary still covers everything.
        model.setFilter("2");
        QCOMPARE(model.count(), 1);
        model.setFilter("");
        QCOMPARE(model.categories(), categories);
        // A new category drops the old one's group.
        model.setCategory("system");
        QCOMPARE(model.group(), QString());
        QCOMPARE(model.count(), 1);
        model.setCategory("");
        QCOMPARE(model.count(), 8);
        QCOMPARE(categorySpy.count(), 4);
        QCOMPARE(groupSpy.count(), 2);
        // A group can't stand without its category.
        model.setGroup("Browser");
        QCOMPARE(model.group(), QString());
    }

    void smallRatesReadInKilobytes() {
        // The tests run in English; the Translator sets the default locale.
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        QCOMPARE(SensorModel::formatReading(0, 2, "MB/s"), QString("0.0 KB/s"));
        QCOMPARE(SensorModel::formatReading(0.0032, 2, "MB/s"), QString("3.2 KB/s"));
        QCOMPARE(SensorModel::formatReading(0.4567, 2, "MB/s"), QString("457 KB/s"));
        // What would round to 1,000 KB/s is 1.00 MB/s.
        QCOMPARE(SensorModel::formatReading(0.9997, 2, "MB/s"), QString("1.00 MB/s"));
        QCOMPARE(SensorModel::formatReading(12.345, 2, "MB/s"), QString("12.35 MB/s"));
        QCOMPARE(SensorModel::formatReading(1234.5, 0, "MHz"), QString("1,235 MHz"));
        QCOMPARE(SensorModel::formatReading(0.5, 1, "%"), QString("0.5 %"));
    }

    void hotTemperaturesStandOut() {
        QCOMPARE(SensorModel::level("°C", 60), 0);
        QCOMPARE(SensorModel::level("°C", 80), 1);
        QCOMPARE(SensorModel::level("°C", 95), 2);
        QCOMPARE(SensorModel::level("%", 99), 0);
    }

    void widgetIsPlacedOnTheFirstLaunchOnly() {
        WidgetHome h;
        QCOMPARE(h.setup.firstLaunch(), WidgetSetup::Placed);
        QVERIFY(QFileInfo(h.setup.pluginDir()).isSymLink());
        QCOMPARE(QFileInfo(h.setup.pluginDir()).symLinkTarget(), h.setup.widgetDir);
        QCOMPARE(h.commands, (QList<QStringList>{{"bar", "put", "noir.rig", "--section", "right"}}));

        // Taken off the bar by hand: the next launch leaves it off.
        QCOMPARE(h.setup.firstLaunch(), WidgetSetup::AlreadyDone);
        QCOMPARE(h.commands.size(), 1);
    }

    void widgetRepairsALinkToAMovedInstall() {
        WidgetHome h;
        h.setup.firstLaunch();
        const QString old = h.setup.widgetDir;
        QDir(h.dir.path()).mkpath("usr/share/rig/widget");
        write(h.dir.path() + "/usr/share/rig/widget/manifest.json", "{}\n");
        h.setup.widgetDir = h.dir.path() + "/usr/share/rig/widget";
        QDir(old).removeRecursively();

        QCOMPARE(h.setup.firstLaunch(), WidgetSetup::AlreadyDone);
        QCOMPARE(QFileInfo(h.setup.pluginDir()).symLinkTarget(), h.setup.widgetDir);
        QCOMPARE(h.commands.size(), 1); // repaired, not put on the bar again
    }

    void widgetLeavesTheUsersOwnCopy() {
        WidgetHome h;
        QDir().mkpath(h.setup.pluginDir());
        write(h.setup.pluginDir() + "/manifest.json", "{\"mine\": true}\n");

        QCOMPARE(h.setup.firstLaunch(), WidgetSetup::Placed);
        QVERIFY(!QFileInfo(h.setup.pluginDir()).isSymLink());
        QCOMPARE(h.setup.remove(), WidgetSetup::UsersOwnCopy);
        QVERIFY(QFileInfo::exists(h.setup.pluginDir() + "/manifest.json"));
        QCOMPARE(h.commands.size(), 1); // never omarchy plugin remove on a real folder
    }

    void widgetRemovedStaysRemoved() {
        WidgetHome h;
        h.setup.firstLaunch();
        QCOMPARE(h.setup.remove(), WidgetSetup::Removed);
        QVERIFY(!QFileInfo(h.setup.pluginDir()).isSymLink());
        QVERIFY(QFileInfo::exists(h.setup.widgetDir + "/manifest.json")); // the install is untouched
        QCOMPARE(h.commands.last(), (QStringList{"plugin", "remove", "noir.rig", "--yes"}));
        QCOMPARE(h.setup.firstLaunch(), WidgetSetup::AlreadyDone);

        // Asked for again, it comes back.
        QCOMPARE(h.setup.install(), WidgetSetup::Placed);
        QVERIFY(QFileInfo(h.setup.pluginDir()).isSymLink());
    }

    void widgetNeedsOmarchyAndTheInstalledWidget() {
        WidgetHome h;
        h.setup.omarchyFound = false;
        QCOMPARE(h.setup.firstLaunch(), WidgetSetup::NotOmarchy);
        h.setup.omarchyFound = true;
        h.setup.widgetDir.clear();
        QCOMPARE(h.setup.firstLaunch(), WidgetSetup::NoWidget);
        QVERIFY(h.commands.isEmpty());
        QVERIFY(!QFileInfo::exists(h.setup.pluginDir()));
        QVERIFY(!QFileInfo::exists(h.setup.markPath())); // tried again once it's installed
    }

    void commandLineAnswersWithoutAWindow() {
        QCOMPARE(runCommandLine({"rig"}), -1);
        QCOMPARE(runCommandLine({"rig", "--version"}), 0);
        QCOMPARE(runCommandLine({"rig", "frobnicate"}), 1);
        QCOMPARE(runCommandLine({"rig", "report", "--yaml"}), 1);
        QCOMPARE(runCommandLine({"rig", "widget"}), 1);
        QCOMPARE(runCommandLine({"rig", "widget", "frobnicate"}), 1);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        QTemporaryDir machine;
        Backend backend(fakeMachine(machine.path()));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // The sensors fill from the worker thread, a card per part.
        QVERIFY(item(window->contentItem(), "sensorView"));
        QTRY_VERIFY(backend.sensors()->count() > 5);
        QTRY_VERIFY(backend.sensors()->sections().size() > 1);
        QTRY_COMPARE(countItems(window->contentItem(), "sensorCard"), int(backend.sensors()->sections().size()));
        QTRY_COMPARE(backend.summary().size(), 6);

        QCOMPARE(window->property("mode").toInt(), 1);
        QTest::keyClick(window, '1');
        QCOMPARE(window->property("mode").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(window->property("mode").toInt(), 1);

        auto *status = item(window->contentItem(), "status");
        QVERIFY(status);
        QCOMPARE(status->property("text").toString(), QString("Live, every second"));
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(backend.paused());
        QCOMPARE(backend.interval(), 0);
        QCOMPARE(status->property("text").toString(), QString("Paused"));
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(!backend.paused());

        // Behind other windows it keeps sampling, only more slowly.
        backend.setActive(false);
        QCOMPARE(backend.interval(), 5000);
        QCOMPARE(status->property("text").toString(), QString("In the background, every 5 seconds"));
        backend.setActive(true);

        // The graphs: one per temperature, over the last five minutes.
        QTest::keyClick(window, '3');
        QCOMPARE(window->property("mode").toInt(), 2);
        // Three temperatures, the drive's reads and writes, the card's traffic.
        QTRY_COMPARE(backend.sensors()->graphed().size(), 7);
        QTRY_COMPARE(countItems(window->contentItem(), "graphCard"), 7);
        QCOMPARE(countItems(window->contentItem(), "ringGauge"), 7);
        QCOMPARE(countItems(window->contentItem(), "summaryCard"), 6);
        auto *span = item(window->contentItem(), "spanLabel");
        QVERIFY(span);
        QCOMPARE(span->property("text").toString(), QString("Last 5 minutes"));
        QTest::keyClick(window, '-');
        QCOMPARE(span->property("text").toString(), QString("Last 15 minutes"));
        QTest::keyClick(window, '+');
        QTest::keyClick(window, '+');
        QCOMPARE(span->property("text").toString(), QString("Last 1 minute"));
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(window->property("mode").toInt(), 3);

        // The processes: read only while shown, kernel threads left out.
        QVERIFY(backend.processesShown());
        auto *processList = item(window->contentItem(), "processList");
        QVERIFY(processList);
        QTRY_COMPARE(processList->property("count").toInt(), 1);
        QTRY_COMPARE(countItems(window->contentItem(), "cpuPill"), 1);
        QCOMPARE(countItems(window->contentItem(), "memoryPill"), 1);
        auto *processCount = item(window->contentItem(), "processCount");
        QCOMPARE(processCount->property("text").toString(), QString("1 process"));
        QTest::keyClick(window, 'M');
        QCOMPARE(backend.processes()->sortBy(), QString("memory"));

        // Typing a filter: single keys go to the field, not the shortcuts.
        auto *filter = item(window->contentItem(), "filterField");
        QTest::keyClick(window, '/');
        QTRY_VERIFY(filter->hasActiveFocus());
        QTest::keyClick(window, 'q');
        QTest::keyClick(window, '2');
        QCOMPARE(window->property("mode").toInt(), 3);
        QCOMPARE(backend.processes()->filter(), QString("q2"));
        QCOMPARE(processList->property("count").toInt(), 0);
        QCOMPARE(processCount->property("text").toString(), QString("0 of 1 shown"));
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(backend.processes()->filter(), QString());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!filter->hasActiveFocus());

        // K asks before ending; Escape leaves the process alone.
        auto *endDialog = window->findChild<QObject *>("endDialog");
        QVERIFY(endDialog);
        QTest::keyClick(window, 'K');
        QTRY_VERIFY(endDialog->property("opened").toBool());
        QTest::keyClick(window, 'Q');
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!endDialog->property("visible").toBool());
        QCOMPARE(item(window->contentItem(), "processMessage")->property("text").toString(), QString());

        // A card per kind of process running: the editor, an app. Clicking
        // the card narrows the table to it, and its app to that app alone.
        ProcessModel *model = backend.processes();
        auto *apps = item(window->contentItem(), "category_apps");
        QVERIFY(apps);
        QTRY_VERIFY(apps->isVisible());
        QVERIFY(!item(window->contentItem(), "category_system")->isVisible());
        auto click = [window](QQuickItem *target) {
            QTest::mouseClick(window, Qt::LeftButton, {},
                              target->mapToScene(QPointF(target->width() / 2, target->height() - 4)).toPoint());
        };
        auto *chip = item(window->contentItem(), "narrowChip");
        QVERIFY(!chip->isVisible());
        click(apps);
        QCOMPARE(model->category(), QString("apps"));
        QVERIFY(chip->isVisible());
        QCOMPARE(processCount->property("text").toString(), QString("1 of 1 shown"));
        // With the shortcuts open, Escape closes them and leaves the kind picked.
        auto *shortcuts = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(shortcuts->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!shortcuts->property("visible").toBool());
        QCOMPARE(model->category(), QString("apps"));
        auto *editorGroup = item(apps, "categoryGroup");
        QVERIFY(editorGroup);
        QTest::mouseClick(window, Qt::LeftButton, {},
                          editorGroup->mapToScene(QPointF(editorGroup->width() / 2, editorGroup->height() / 2)).toPoint());
        QCOMPARE(model->group(), QString("editor"));
        QCOMPARE(model->category(), QString("apps"));
        // Escape steps back out, a level at a time.
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(model->group(), QString());
        QCOMPARE(model->category(), QString("apps"));
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(model->category(), QString());
        QVERIFY(!chip->isVisible());

        // The selected process can be ended with the mouse too.
        auto *endButton = item(window->contentItem(), "endSelectedButton");
        QVERIFY(endButton);
        QTRY_VERIFY(endButton->isVisible());
        QCOMPARE(endButton->property("text").toString(), QString("End editor…"));
        click(endButton);
        QTRY_VERIFY(endDialog->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!endDialog->property("visible").toBool());

        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(window->property("mode").toInt(), 0);
        QVERIFY(!backend.processesShown());
        QTest::keyClick(window, '2');

        QTest::keyClick(window, 'R');
        QTest::keyClick(window, Qt::Key_End);

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    // The README's picture of the Processes tab, of a made-up machine in the
    // default palette, so it shows nobody's own processes or theme:
    // RIG_README_SCREENSHOT=docs/processes.png build/rig_tests readmeScreenshotOfTheProcesses
    void readmeScreenshotOfTheProcesses() {
        const QString out = qEnvironmentVariable("RIG_README_SCREENSHOT");
        if (out.isEmpty())
            QSKIP("Set RIG_README_SCREENSHOT to the file to write");

        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        QTemporaryDir machine;
        Backend backend(fakeMachine(machine.path()));

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(1080, 720);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // On the tab, then the sampler stops reading the fake machine's
        // processes, so these stay as they are.
        QTest::keyClick(window, '4');
        QTRY_VERIFY(backend.processes()->total() > 0);
        backend.setProcessesShown(false);

        const double mib = 1048576;
        auto p = [](int pid, const QString &name, const QString &user, const QString &command, double cpu,
                    double memory, const QString &category, const QString &group) {
            return QVariantMap{{"pid", pid},         {"name", name},     {"user", user},
                               {"command", command}, {"cpu", cpu},       {"memory", memory},
                               {"threads", 4},       {"started", pid},   {"category", category},
                               {"group", group.isEmpty() ? name : group}};
        };
        ProcessModel *model = backend.processes();
        model->setMemoryTotal(16384 * mib);
        model->update({
            p(4210, "firefox", "ada", "/usr/lib/firefox/firefox", 6.4, 1180 * mib, "apps", "Firefox"),
            p(4388, "Isolated Web Co", "ada", "/usr/lib/firefox/firefox -contentproc -isForBrowser", 3.1, 642 * mib, "apps", "Firefox"),
            p(4401, "Isolated Web Co", "ada", "/usr/lib/firefox/firefox -contentproc -isForBrowser", 0.4, 318 * mib, "apps", "Firefox"),
            p(4467, "RDD Process", "ada", "/usr/lib/firefox/firefox -contentproc -parentBuildID", 0.2, 96 * mib, "apps", "Firefox"),
            p(5120, "obsidian", "ada", "/usr/lib/electron/electron /usr/lib/obsidian/app.asar", 0.6, 412 * mib, "apps", "Obsidian"),
            p(5161, "obsidian", "ada", "/usr/lib/electron/electron --type=renderer", 0.3, 208 * mib, "apps", "Obsidian"),
            p(5630, "spotify", "ada", "/opt/spotify/spotify", 1.2, 344 * mib, "apps", "Spotify"),
            p(6012, "cargo", "ada", "cargo build --release", 1.8, 210 * mib, "terminals", ""),
            p(6044, "rustc", "ada", "rustc --crate-name tracker --edition=2021 src/main.rs", 38.6, 1540 * mib, "terminals", ""),
            p(6051, "rustc", "ada", "rustc --crate-name serde_json --edition=2021", 12.2, 486 * mib, "terminals", ""),
            p(5902, "nvim", "ada", "nvim src/main.rs", 0.3, 88 * mib, "terminals", ""),
            p(5871, "zsh", "ada", "-zsh", 0, 9 * mib, "terminals", ""),
            p(5874, "zsh", "ada", "-zsh", 0, 8 * mib, "terminals", ""),
            p(2210, "syncthing", "ada", "/usr/bin/syncthing serve --no-browser", 0.8, 132 * mib, "background", "syncthing"),
            p(2266, "gnome-keyring-d", "ada", "/usr/bin/gnome-keyring-daemon --foreground", 0, 14 * mib, "background", "gnome-keyring-daemon"),
            p(1304, "Hyprland", "ada", "Hyprland", 2.4, 236 * mib, "desktop", ""),
            p(1411, "quickshell", "ada", "quickshell -p /usr/share/omarchy/shell", 0.9, 318 * mib, "desktop", ""),
            p(1116, "pipewire", "ada", "/usr/bin/pipewire", 0.4, 18 * mib, "desktop", ""),
            p(1118, "wireplumber", "ada", "/usr/bin/wireplumber", 0.1, 26 * mib, "desktop", ""),
            p(1460, "xdg-desktop-por", "ada", "/usr/lib/xdg-desktop-portal", 0, 22 * mib, "desktop", ""),
            p(1, "systemd", "root", "/sbin/init", 0, 14 * mib, "system", ""),
            p(402, "systemd-journal", "root", "/usr/lib/systemd/systemd-journald", 0.1, 38 * mib, "system", "systemd-journald"),
            p(688, "NetworkManager", "root", "/usr/bin/NetworkManager --no-daemon", 0.1, 21 * mib, "system", "NetworkManager"),
            p(702, "bluetoothd", "root", "/usr/lib/bluetooth/bluetoothd", 0, 7 * mib, "system", "bluetooth"),
            p(731, "systemd-logind", "root", "/usr/lib/systemd/systemd-logind", 0, 9 * mib, "system", "systemd-logind"),
        });
        // The rings fill, then settle.
        QTest::qWait(1200);

        const QImage shot = window->grabWindow();
        QVERIFY(!shot.isNull());
        QVERIFY2(shot.save(out), qPrintable(out));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(RigTests)
#include "rig_tests.moc"

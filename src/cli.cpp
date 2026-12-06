#include "cli.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QTextStream>

#include "hardware.h"
#include "sensormodel.h"

namespace {

const char *usage = "Usage: rig [report [--json]]\n"
                    "\n"
                    "  rig                 open the window\n"
                    "  rig report          print the summary and one reading of every sensor\n"
                    "  rig report --json   the same, as JSON\n"
                    "  rig --version       print the version\n";

} // namespace

int runCommandLine(const QStringList &arguments) {
    QTextStream out(stdout);
    QTextStream err(stderr);
    const QStringList args = arguments.mid(1);
    if (args.isEmpty())
        return -1;
    if (args == QStringList{"--help"} || args == QStringList{"-h"}) {
        out << usage;
        return 0;
    }
    if (args == QStringList{"--version"}) {
        out << "rig 0.1.0\n";
        return 0;
    }
    if (args.first() != "report") {
        err << "rig: unknown command: " << args.join(' ') << "\n\n" << usage;
        return 1;
    }
    const bool json = args.contains("--json");
    for (const QString &a : args.mid(1))
        if (a != "--json") {
            err << "rig: unknown option: " << a << "\n";
            return 1;
        }

    // Usage is the change between two readings of /proc/stat.
    Hardware hardware;
    QThread::msleep(500);
    const QVariantList summary = hardware.summary();
    const QVariantList sensors = hardware.sample();

    if (json) {
        QJsonObject root;
        root["summary"] = QJsonArray::fromVariantList(summary);
        root["sensors"] = QJsonArray::fromVariantList(sensors);
        out << QJsonDocument(root).toJson(QJsonDocument::Indented);
        return 0;
    }

    for (const QVariant &card : summary) {
        const QVariantMap c = card.toMap();
        out << c.value("title").toString() << "\n";
        for (const QVariant &row : c.value("rows").toList())
            out << "  " << row.toMap().value("label").toString() << ": " << row.toMap().value("value").toString()
                << "\n";
        out << "\n";
    }
    QString section;
    for (const QVariant &reading : sensors) {
        const QVariantMap r = reading.toMap();
        if (r.value("section").toString() != section) {
            section = r.value("section").toString();
            out << section << "\n";
        }
        out << "  " << r.value("label").toString() << ": ";
        if (r.contains("value"))
            out << SensorModel::formatReading(r.value("value").toDouble(), r.value("decimals").toInt(),
                                              r.value("unit").toString());
        else
            out << r.value("text").toString();
        out << "\n";
    }
    return 0;
}

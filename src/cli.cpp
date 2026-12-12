#include "cli.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <QTextStream>

#include "hardware.h"
#include "sensormodel.h"
#include "widgetsetup.h"

namespace {

const char *usage = "Usage: rig [report [--json] | widget install|remove]\n"
                    "\n"
                    "  rig                 open the window\n"
                    "  rig report          print the summary and one reading of every sensor\n"
                    "  rig report --json   the same, as JSON\n"
                    "  rig widget install  put the Omarchy bar widget on the bar\n"
                    "  rig widget remove   take it off the bar, and don't put it back\n"
                    "  rig --version       print the version\n";

int runWidgetCommand(const QStringList &args, QTextStream &out, QTextStream &err) {
    if (args != QStringList{"install"} && args != QStringList{"remove"}) {
        err << "rig: widget takes install or remove\n\n" << usage;
        return 1;
    }
    WidgetSetup setup;
    const QString plugin = setup.pluginDir();
    switch (args.first() == "install" ? setup.install() : setup.remove()) {
    case WidgetSetup::NotOmarchy:
        if (args.first() == "remove") {
            out << "Rig won't put the bar widget on the bar.\n";
            return 0;
        }
        err << "rig: the bar widget needs Omarchy, and Omarchy isn't set up for this user\n";
        return 1;
    case WidgetSetup::NoWidget:
        err << "rig: the bar widget isn't installed beside Rig; install Rig with cmake --install or its package\n";
        return 1;
    case WidgetSetup::Placed:
        out << "The bar widget is on the bar, from " << plugin << "\n";
        return 0;
    case WidgetSetup::Removed:
        out << "The bar widget is off the bar, and Rig won't put it back. rig widget install brings it back.\n";
        return 0;
    case WidgetSetup::UsersOwnCopy:
        out << plugin << " is a copy of your own, so it's left there. Rig won't put the widget on the bar again; "
            << "remove it with: omarchy plugin remove " << WidgetSetup::pluginId << "\n";
        return 0;
    case WidgetSetup::AlreadyDone:
        return 0;
    }
    return 0;
}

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
        out << "rig 0.3.0\n";
        return 0;
    }
    if (args.first() == "widget")
        return runWidgetCommand(args.mid(1), out, err);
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

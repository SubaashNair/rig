#include "widgetsetup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace {

// The widget beside an installed app: XDG data dirs cover ~/.local and /usr,
// and the app's own prefix covers any other `cmake --install --prefix`.
QString findWidget() {
    const QString found = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "rig/widget",
                                                 QStandardPaths::LocateDirectory);
    if (!found.isEmpty() && QFileInfo::exists(found + "/manifest.json"))
        return QDir(found).canonicalPath();
    const QString beside = QCoreApplication::applicationDirPath() + "/../share/rig/widget";
    if (QFileInfo::exists(beside + "/manifest.json"))
        return QDir(beside).canonicalPath();
    return {};
}

} // namespace

WidgetSetup::WidgetSetup() {
    home = QDir::homePath();
    const QString xdgState = qEnvironmentVariable("XDG_STATE_HOME");
    stateDir = (xdgState.isEmpty() ? home + "/.local/state" : xdgState) + "/rig";
    if (QCoreApplication::instance())
        widgetDir = findWidget();
    omarchyFound = !QStandardPaths::findExecutable("omarchy").isEmpty();
    runOmarchy = [](const QStringList &args) { QProcess::execute("omarchy", args); };
}

QString WidgetSetup::pluginDir() const { return home + "/.config/omarchy/plugins/" + pluginId; }

QString WidgetSetup::markPath() const { return stateDir + "/widget-placed"; }

bool WidgetSetup::omarchyHere() const { return omarchyFound && QFileInfo(home + "/.config/omarchy").isDir(); }

void WidgetSetup::link() const {
    const QFileInfo plugin(pluginDir());
    if (plugin.isSymLink() && !plugin.exists())
        QFile::remove(pluginDir()); // dangling: the install it pointed at is gone
    else if (plugin.exists() || plugin.isSymLink())
        return;
    QDir().mkpath(plugin.absolutePath());
    QFile::link(widgetDir, pluginDir());
}

void WidgetSetup::mark() const {
    QDir().mkpath(stateDir);
    QFile file(markPath());
    if (file.open(QIODevice::WriteOnly))
        file.write("The bar widget was placed once; Rig won't put it on the bar again.\n");
}

WidgetSetup::Result WidgetSetup::firstLaunch() {
    if (!omarchyHere())
        return NotOmarchy;
    if (widgetDir.isEmpty())
        return NoWidget;
    const QFileInfo plugin(pluginDir());
    if (plugin.isSymLink() && !plugin.exists())
        link(); // repaired even after the first launch, so a reinstall elsewhere keeps working
    if (QFileInfo::exists(markPath()))
        return AlreadyDone;
    return install();
}

WidgetSetup::Result WidgetSetup::install() {
    if (!omarchyHere())
        return NotOmarchy;
    if (widgetDir.isEmpty())
        return NoWidget;
    link();
    if (!QFileInfo::exists(pluginDir() + "/manifest.json"))
        return NoWidget;
    runOmarchy({"bar", "put", pluginId, "--section", "right"});
    mark();
    return Placed;
}

WidgetSetup::Result WidgetSetup::remove() {
    // Marked first, so a widget taken off by hand before Omarchy is set up
    // still never comes back.
    mark();
    if (!omarchyHere())
        return NotOmarchy;
    const QFileInfo plugin(pluginDir());
    if (!plugin.isSymLink())
        return plugin.exists() ? UsersOwnCopy : Removed;
    // Omarchy's own removal takes it off the bar and deletes only the link.
    runOmarchy({"plugin", "remove", pluginId, "--yes"});
    if (QFileInfo(pluginDir()).isSymLink())
        QFile::remove(pluginDir());
    return Removed;
}

#pragma once

#include <QString>
#include <QStringList>
#include <functional>

// Rig installs its Omarchy bar widget beside the app (share/rig/widget), but
// Omarchy loads plugins only from ~/.config/omarchy/plugins, so the app links
// it there itself. On the first launch it links the widget and puts it on the
// bar, once: a widget the user takes off the bar is never put back.
// `rig widget install` and `rig widget remove` do the same on request.
class WidgetSetup {
public:
    // The plugin's id, as widget/manifest.json gives it.
    static constexpr const char *pluginId = "noir.rig";

    // What a step did, for the command line and the tests.
    enum Result {
        NotOmarchy,   // no Omarchy here: nothing done
        NoWidget,     // the widget isn't installed beside the app
        AlreadyDone,  // placed before; left as it is
        Placed,       // linked (or found) and put on the bar
        Removed,      // unlinked and taken off the bar
        UsersOwnCopy, // the plugin folder is a copy of the user's, left alone
    };

    // Paths and the Omarchy command are filled in from the environment;
    // the tests point them at a scratch home instead.
    WidgetSetup();

    QString home;
    QString stateDir;   // where the "placed once" mark is kept
    QString widgetDir;  // the installed widget, or empty
    bool omarchyFound = false;
    // Runs an `omarchy` command, as its arguments after `omarchy`.
    std::function<void(const QStringList &)> runOmarchy;

    QString pluginDir() const;
    QString markPath() const;

    // At app start: repairs a link left dangling by a moved install, and the
    // first time only, links the widget and puts it on the bar.
    Result firstLaunch();
    // `rig widget install`: links the widget and puts it on the bar, again.
    Result install();
    // `rig widget remove`: unlinks the widget and takes it off the bar, for good.
    Result remove();

private:
    bool omarchyHere() const;
    // Links pluginDir() to widgetDir, replacing a dangling link. A folder
    // already there, or a link that works, is left as it is.
    void link() const;
    void mark() const;
};

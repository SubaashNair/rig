#pragma once

#include <QStringList>

// The commands that need no display: `rig report [--json]`, `--help` and
// `--version`. Returns the exit code, or -1 when the arguments ask for the
// window instead.
int runCommandLine(const QStringList &arguments);

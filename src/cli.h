#pragma once

#include <QStringList>

// True for no arguments and "open", which start the window.
bool isGuiCommand(const QStringList &args);
// Runs a headless command; returns the exit code.
int runCli(QStringList args);

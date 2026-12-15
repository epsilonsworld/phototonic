// EPM: starting other Amiga programs and setting the Workbench backdrop
#ifndef EPMSYSTEM_H
#define EPMSYSTEM_H

#include <QString>
#include <QStringList>

namespace EpmSystem {
    // Runs an AmigaDOS command line in the background (like "Run"); false if it couldn't start
    bool runAsync(const QString &commandLine);

    // Runs an AmigaDOS command line, waits for it and returns its output lines
    QStringList runCapture(const QString &commandLine);

    // Shows the picture as the Workbench backdrop ("Use" in the WBPattern prefs; until the next
    // reboot) and, if save is true, also saves it as the default. Keeps the other WBPattern
    // settings (placement, dithering, drawer and screen patterns). *why is set on failure.
    bool setBackdrop(const QString &amigaPath, bool save, QString *why = nullptr);

    // Diagnostics: with  setenv EPM_TRACE 1  each line goes to the Shell (stderr); with
    // setenv EPM_TRACE RAM:trace.txt  (any name with a colon) it is appended to that file.
    // Every line starts with the milliseconds since the first one.
    bool traceOn();
    void trace(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
}

#endif

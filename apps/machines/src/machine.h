#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

// A machine is a folder, ~/.local/share/wayland95/machines/ID/, with
//   machine.json   what it is (the presets' keys, plus name, cd, floppy, rom,
//                  boot, extra and snapshots)
//   disk.qcow2     its hard disk
//   pram.qcow2     a Macintosh's settings memory (a disk, so snapshots have it too)
//   qemu.log       what QEMU said the last time
// "engine" says what runs it. There's only "qemu" now; a machine for another
// emulator would have its own way to make a command here.
namespace Machine {

// the presets (presets.json), in the wizard's order
QVariantList presets();
QVariantMap preset(const QString &id);

QString rootFolder();
QString folder(const QString &id);
QString disk(const QString &id);
QString pram(const QString &id);
QString log(const QString &id);
// where a running machine listens for commands (QMP), and its process
QString socket(const QString &id);
QString pidFile(const QString &id);

QStringList ids();
bool validId(const QString &id);
QVariantMap read(const QString &id);
QString write(const QString &id, const QVariantMap &config); // "" or what went wrong

// a program of QEMU's ("" if it isn't installed), looked for in
// W95_MACHINES_QEMU first (for tests), then as any program
QString program(const QString &name);
QString emulator(const QVariantMap &config);
// the Debian package that has the emulator for an architecture
QString packageFor(const QString &arch);
bool canUseKvm(const QString &arch);

// what QEMU is started with. `loadSnapshot`: go on from that one
QStringList arguments(const QVariantMap &config, const QString &loadSnapshot = QString());
// the same as a line for a terminal
QString commandLine(const QVariantMap &config);

// starts it, detached: "" or what went wrong
QString start(const QVariantMap &config, const QString &loadSnapshot = QString());
// the process that runs it (0: none). Only ever this machine's own QEMU: a
// number left in pidFile by one long gone may be another program's by now
qint64 pid(const QString &id);

}

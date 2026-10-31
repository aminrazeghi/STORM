#ifndef FAKEFOAMINSTALL_H
#define FAKEFOAMINSTALL_H

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QStringList>
#include <QTemporaryDir>

#include <functional>

// Pump the Qt event loop until predicate() returns true or timeout_ms elapses.
inline bool pumpUntil(const std::function<bool()> &predicate, int timeout_ms = 5000) {
  QDeadlineTimer deadline(timeout_ms);
  while (!predicate()) {
    if (deadline.hasExpired())
      return false;
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  }
  return true;
}

// A small installation on disk: a real bashrc, sourced by a real bash, and real
// executables that report what they received.
class FakeFoamInstall {
public:
  explicit FakeFoamInstall(const QByteArray &version = "v2306") {
    const QDir root(m_dir.path());
    root.mkpath("etc");
    root.mkpath("bin");

    QFile bashrc(root.filePath("etc/bashrc"));
    if (bashrc.open(QIODevice::WriteOnly))
      bashrc.write("[ $# -eq 0 ] || exit 1\n"
                   "export WM_PROJECT_DIR=\"" + root.path().toLocal8Bit() + "\"\n"
                   "export WM_PROJECT_VERSION=" + version + "\n"
                   "export FOAM_ETC=\"$WM_PROJECT_DIR/etc\"\n"
                   "export FOAM_APPBIN=\"$WM_PROJECT_DIR/bin\"\n"
                   "export PATH=\"$FOAM_APPBIN:$PATH\"\n"
                   "export MULTILINE=$'first\\nsecond'\n"
                   "echo noise\n");
  }

  QString root() const { return m_dir.path(); }
  QString bashrc() const { return m_dir.filePath("etc/bashrc"); }

  void addProgram(const QString &name, const QByteArray &script) {
    QFile file(m_dir.filePath("bin/" + name));
    if (file.open(QIODevice::WriteOnly)) {
      file.write("#!/bin/sh\n" + script);
      file.close();
      file.setPermissions(file.permissions() | QFile::ExeOwner);
    }
  }

  void addPrograms(const QStringList &names) {
    for (const QString &name : names)
      addProgram(name, "exit 0\n");
  }

private:
  QTemporaryDir m_dir;
};

#endif // FAKEFOAMINSTALL_H

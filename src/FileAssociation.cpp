#include "FileAssociation.h"

#include "Logger.h"
#include "TerminalLauncher.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <shlobj.h>
#endif

namespace {

// A desktop entry's Exec argument, quoted as the specification asks
QString quotedExec(const QString &path) {
  QString quoted = path;
  for (const QString &special : {QStringLiteral("\\"), QStringLiteral("\""), QStringLiteral("`"), QStringLiteral("$")})
    quoted.replace(special, QStringLiteral("\\") + special);
  return QLatin1Char('"') + quoted + QLatin1Char('"');
}

bool writeText(const QString &path, const QByteArray &text, QString *error) {
  if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
    *error = QObject::tr("Cannot create %1").arg(QFileInfo(path).absolutePath());
    return false;
  }
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit()) {
    *error = QObject::tr("Cannot write %1: %2").arg(path, file.errorString());
    return false;
  }
  return true;
}

// Runs a desktop tool if the system has it, without STORM's or the AppImage's variables
void runTool(const QString &program, const QStringList &arguments) {
  const QString path = QStandardPaths::findExecutable(program);
  if (path.isEmpty())
    return;
  QProcess process;
  process.setProcessEnvironment(TerminalLauncher::externalEnvironment());
  process.start(path, arguments);
  if (!process.waitForFinished(15000))
    process.kill();
}

} // namespace

FileAssociation::FileAssociation(const QString &dataHome, const QString &iconFile, QObject *parent)
    : QObject(parent), m_dataHome(dataHome), m_iconFile(iconFile) {
  if (m_dataHome.isEmpty())
    m_dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  m_launcher = launcherFor(QProcessEnvironment::systemEnvironment(), QCoreApplication::applicationFilePath());
}

QString FileAssociation::launcherFor(const QProcessEnvironment &environment, const QString &program) {
  for (const char *name : {"APPIMAGE", "STORM_LAUNCHER"}) {
    const QString value = environment.value(QString::fromLatin1(name));
    if (!value.isEmpty() && QFileInfo(value).isFile())
      return QFileInfo(value).absoluteFilePath();
  }
  return QFileInfo(program).absoluteFilePath();
}

QString FileAssociation::mimeXml() {
  return QStringLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="%1">
    <comment>STORM project</comment>
    <sub-class-of type="application/json"/>
    <icon name="application-x-storm-project"/>
    <glob pattern="*.storm"/>
  </mime-type>
</mime-info>
)")
      .arg(QLatin1String(kMimeType));
}

QString FileAssociation::desktopEntry(const QString &launcher) {
  return QStringLiteral("[Desktop Entry]\n"
                        "Type=Application\n"
                        "Name=STORM\n"
                        "Comment=Desktop GUI for OpenFOAM simulations\n"
                        "Exec=%1 %f\n"
                        "Icon=storm\n"
                        "Categories=Science;Engineering;\n"
                        "MimeType=%2;\n"
                        "Terminal=false\n"
                        "X-STORM-Registered=true\n")
      .arg(quotedExec(launcher), QLatin1String(kMimeType));
}

QString FileAssociation::desktopPath() const {
  return QDir(m_dataHome).filePath(QStringLiteral("applications/") + QLatin1String(kDesktopFile));
}

QString FileAssociation::mimePath() const { return QDir(m_dataHome).filePath(QStringLiteral("mime/packages/storm-project.xml")); }

bool FileAssociation::supported() const {
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
  return true;
#else
  return false;
#endif
}

bool FileAssociation::registered() const {
#if defined(Q_OS_WIN)
  QSettings classes(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes"), QSettings::NativeFormat);
  const QString command = classes.value(QStringLiteral("STORM.Project/shell/open/command/Default")).toString();
  return classes.value(QStringLiteral(".storm/Default")).toString() == QLatin1String("STORM.Project") &&
         command.contains(QDir::toNativeSeparators(m_launcher), Qt::CaseInsensitive);
#elif defined(Q_OS_LINUX)
  QFile desktop(desktopPath());
  if (!QFile::exists(mimePath()) || !desktop.open(QIODevice::ReadOnly))
    return false;
  return QString::fromUtf8(desktop.readAll()).contains(QStringLiteral("Exec=") + quotedExec(m_launcher) + QStringLiteral(" %f"));
#else
  return false;
#endif
}

bool FileAssociation::registerFileType() {
  QString error;
#if defined(Q_OS_WIN)
  const bool done = registerWindows(&error);
#elif defined(Q_OS_LINUX)
  const bool done = registerLinux(&error);
#else
  const bool done = false;
  error = tr("This system's file types cannot be set from STORM.");
#endif
  if (!done) {
    emit errorOccurred(tr("STORM could not be set to open .storm files: %1").arg(error));
    return false;
  }
  Logger::info(tr(".storm files now open with %1").arg(m_launcher));
  emit registeredChanged();
  return true;
}

void FileAssociation::followLauncher() {
#if defined(Q_OS_LINUX)
  QFile desktop(desktopPath());
  if (!desktop.open(QIODevice::ReadOnly) || !desktop.readAll().contains("X-STORM-Registered=true"))
    return;
  desktop.close();
#elif defined(Q_OS_WIN)
  QSettings classes(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes"), QSettings::NativeFormat);
  if (!classes.contains(QStringLiteral("STORM.Project/shell/open/command/Default")))
    return;
#else
  return;
#endif
  if (!registered())
    registerFileType();
}

bool FileAssociation::registerLinux(QString *error) {
  if (!writeText(mimePath(), mimeXml().toUtf8(), error) || !writeText(desktopPath(), desktopEntry(m_launcher).toUtf8(), error))
    return false;
  // STORM's icon, as the app's and the file type's
  if (!m_iconFile.isEmpty() && QFile::exists(m_iconFile)) {
    const QDir icons(QDir(m_dataHome).filePath(QStringLiteral("icons/hicolor/256x256")));
    for (const QString &target : {QStringLiteral("apps/storm.png"), QStringLiteral("mimetypes/application-x-storm-project.png")}) {
      const QString path = icons.filePath(target);
      QDir().mkpath(QFileInfo(path).absolutePath());
      QFile::remove(path);
      QFile::copy(m_iconFile, path);
    }
  }
  if (!m_runsTools)
    return true;
  runTool(QStringLiteral("update-mime-database"), {QDir(m_dataHome).filePath(QStringLiteral("mime"))});
  runTool(QStringLiteral("update-desktop-database"), {QDir(m_dataHome).filePath(QStringLiteral("applications"))});
  runTool(QStringLiteral("xdg-mime"), {QStringLiteral("default"), QLatin1String(kDesktopFile), QLatin1String(kMimeType)});
  runTool(QStringLiteral("gtk-update-icon-cache"),
          {QStringLiteral("-f"), QStringLiteral("-t"), QDir(m_dataHome).filePath(QStringLiteral("icons/hicolor"))});
  return true;
}

bool FileAssociation::registerWindows(QString *error) {
#if defined(Q_OS_WIN)
  QSettings classes(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes"), QSettings::NativeFormat);
  const QString program = QDir::toNativeSeparators(m_launcher);
  classes.setValue(QStringLiteral(".storm/Default"), QStringLiteral("STORM.Project"));
  classes.setValue(QStringLiteral(".storm/Content Type"), QLatin1String(kMimeType));
  classes.setValue(QStringLiteral("STORM.Project/Default"), QStringLiteral("STORM project"));
  classes.setValue(QStringLiteral("STORM.Project/DefaultIcon/Default"), QStringLiteral("\"%1\",0").arg(program));
  classes.setValue(QStringLiteral("STORM.Project/shell/open/command/Default"), QStringLiteral("\"%1\" \"%2\"").arg(program, QStringLiteral("%1")));
  classes.sync();
  if (classes.status() != QSettings::NoError) {
    *error = tr("the registry could not be written");
    return false;
  }
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
  return true;
#else
  Q_UNUSED(error)
  return false;
#endif
}

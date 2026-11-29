#ifndef FILEASSOCIATION_H
#define FILEASSOCIATION_H

#include <QObject>
#include <QProcessEnvironment>
#include <QString>

/**
 * Lets the system open .storm project files with STORM, as the QML singleton FileAssociation
 * (Preferences' Project Files). Linux: the MIME type application/x-storm-project (glob *.storm)
 * in <data home>/mime/packages, a desktop entry storm.desktop that opens it with this STORM
 * (the AppImage, the tar bundle's launcher, or the program), the icons, STORM as the type's
 * default (xdg-mime), and the databases updated. Windows: HKEY_CURRENT_USER\Software\Classes
 * .storm and STORM.Project with its icon and open command. Per user, no administrator
 * rights. Elsewhere it is not supported. A launcher that moved (a new AppImage) is followed
 * on the next start once STORM has been registered (followLauncher).
 */
class FileAssociation : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool supported READ supported CONSTANT)
  Q_PROPERTY(bool registered READ registered NOTIFY registeredChanged)
  // What the system starts with the file: the AppImage, the launcher, or this program
  Q_PROPERTY(QString launcher READ launcher CONSTANT)

public:
  static constexpr const char *kMimeType = "application/x-storm-project";
  static constexpr const char *kDesktopFile = "storm.desktop";

  // dataHome: where the Linux files go, ~/.local/share (XDG_DATA_HOME) when empty;
  // iconFile: a PNG of STORM's icon, copied as the app's and the type's icon
  explicit FileAssociation(const QString &dataHome = {}, const QString &iconFile = {}, QObject *parent = nullptr);

  bool supported() const;
  bool registered() const;
  QString launcher() const { return m_launcher; }
  void setLauncher(const QString &launcher) { m_launcher = launcher; }
  // Off: the files are written, and xdg-mime and the database tools are not run (tests)
  void setRunsTools(bool runs) { m_runsTools = runs; }

  // Registers STORM for .storm files; false with errorOccurred if it could not
  Q_INVOKABLE bool registerFileType();
  // Registered before for another launcher (an AppImage moved or updated): registers again
  void followLauncher();

  // The program the system should start: $APPIMAGE, else $STORM_LAUNCHER (the tar bundle's
  // AppRun), else the running program
  static QString launcherFor(const QProcessEnvironment &environment, const QString &program);
  // Linux's pieces
  static QString mimeXml();
  static QString desktopEntry(const QString &launcher);

signals:
  void registeredChanged();
  void errorOccurred(const QString &message);

private:
  QString desktopPath() const;
  QString mimePath() const;
  bool registerLinux(QString *error);
  bool registerWindows(QString *error);

  QString m_dataHome;
  QString m_iconFile;
  QString m_launcher;
  bool m_runsTools = true;
};

#endif // FILEASSOCIATION_H

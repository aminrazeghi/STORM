#ifndef UPDATECHECKER_H
#define UPDATECHECKER_H

#include <QObject>
#include <QString>

class QNetworkAccessManager;

/**
 * UpdateChecker — the QML singleton Updates: asks GitHub for the latest release of STORM's
 * repository (UpdateCheck::repository) and says whether it is newer than this build
 * (STORM_VERSION). One anonymous HTTPS request, with no details of the user or the project;
 * nothing is downloaded or installed: the title bar links to the release's page.
 */
class UpdateChecker : public QObject {
  Q_OBJECT
  // "idle", "checking", "upToDate", "available", or "failed"
  Q_PROPERTY(QString state READ state NOTIFY changed)
  Q_PROPERTY(bool available READ available NOTIFY changed)
  Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
  // The newest release's version ("0.1.5"), title, and page; empty until a check finds one
  Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY changed)
  Q_PROPERTY(QString releaseName READ releaseName NOTIFY changed)
  Q_PROPERTY(QString releaseUrl READ releaseUrl NOTIFY changed)
  // What the last check found, in a sentence
  Q_PROPERTY(QString message READ message NOTIFY changed)
  Q_PROPERTY(QString repository READ repository CONSTANT)

public:
  explicit UpdateChecker(QObject *parent = nullptr);

  QString state() const { return m_state; }
  bool available() const { return m_state == QLatin1String("available"); }
  QString currentVersion() const;
  QString latestVersion() const { return m_latestVersion; }
  QString releaseName() const { return m_releaseName; }
  QString releaseUrl() const { return m_releaseUrl; }
  QString message() const { return m_message; }
  QString repository() const;

  // Asks GitHub now; ignored while a check is under way. checked follows, with manual as
  // given, so a check asked for by hand can report its result and one at start stay quiet
  Q_INVOKABLE void check(bool manual = false);

signals:
  void changed();
  void checked(bool manual);

private:
  void finish(const QString &state, const QString &message, bool manual);

  QNetworkAccessManager *m_network = nullptr;
  QString m_state = QStringLiteral("idle");
  QString m_latestVersion;
  QString m_releaseName;
  QString m_releaseUrl;
  QString m_message;
};

#endif // !UPDATECHECKER_H

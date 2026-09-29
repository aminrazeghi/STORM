#ifndef LOGGER_H
#define LOGGER_H

#include <QObject>
#include <QString>

/**
 * Logger — application-wide log sink for messages that should appear in the
 * Console widget (project creation, file imports, ...).
 *
 * Safe to call from any thread: receivers living on the GUI thread get the
 * `messageLogged` signal via a queued connection.
 *
 * Usage from C++:
 *   Logger::info("Project created");
 *   Logger::error("Cannot open file: " + path);
 */
class Logger : public QObject {
  Q_OBJECT

public:
  enum class Level { Info, Warning, Error };

  static Logger &instance();

  static void info(const QString &message);
  static void warning(const QString &message);
  static void error(const QString &message);

  void log(Level level, const QString &message);

signals:
  /** Formatted line (timestamp + level + message, newline-terminated). */
  void messageLogged(const QString &line);

private:
  explicit Logger(QObject *parent = nullptr) : QObject(parent) {}
};

#endif // LOGGER_H

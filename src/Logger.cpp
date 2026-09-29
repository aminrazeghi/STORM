#include "Logger.h"

#include <QDateTime>

Logger &Logger::instance() {
  static Logger inst;
  return inst;
}

void Logger::info(const QString &message) {
  instance().log(Level::Info, message);
}

void Logger::warning(const QString &message) {
  instance().log(Level::Warning, message);
}

void Logger::error(const QString &message) {
  instance().log(Level::Error, message);
}

void Logger::log(Level level, const QString &message) {
  QString tag;
  switch (level) {
  case Level::Info:
    tag = QStringLiteral("[info]");
    break;
  case Level::Warning:
    tag = QStringLiteral("[warn]");
    break;
  case Level::Error:
    tag = QStringLiteral("[err] ");
    break;
  }
  const QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss");
  emit messageLogged(QString("[%1] %2 %3\n").arg(timestamp, tag, message));
}

#ifndef APPLICATION_H
#define APPLICATION_H

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QVariantMap>

class Application {
public:
  Application(int argc, char *argv[]);
  ~Application();

  int run();

private:
  void setupGraphicsApi();
  void registerQmlTypes();
  void setupQmlEngine();

  QGuiApplication *m_app;
  QQmlApplicationEngine *m_engine;
  QString m_startupGeometry;
  QString m_startupOpen; // A project file to open
  QVariantMap m_startupProject;
  QString m_startupError;
};

#endif // APPLICATION_H

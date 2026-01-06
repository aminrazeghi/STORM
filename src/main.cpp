#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QStandardItemModel>
#include <QQmlContext>

#include <QVTKRenderWindowAdapter.h>

#include "MyVtkItem.h"

#include "ConfigManager.h"
#include "CurrentProject.h"
#include "ProjectViewItemModel.h"

int main(int argc, char *argv[])
{

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QQuickWindow::setSceneGraphBackend(QSGRendererInterface::OpenGLRhi);
#else
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGLRhi);
#endif
    QSurfaceFormat::setDefaultFormat(QVTKRenderWindowAdapter::defaultFormat());

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif
    QGuiApplication app(argc, argv);

    qmlRegisterType<MyVtkItem>("Vtk", 1, 0, "MyVtkItem");
    // Register CurrentProject as a singleton
    qmlRegisterSingletonInstance("AppConfig", 1, 0, "AppProject", &CurrentProject::instance());
    qmlRegisterSingletonType<ConfigManager>("AppConfig", 1, 0, "ConfigManager",
        [](QQmlEngine *engine, QJSEngine *scriptEngine) -> QObject * {
            Q_UNUSED(engine)
            Q_UNUSED(scriptEngine)
            return new ConfigManager();
        });

    QQmlApplicationEngine engine;

    // project view item on left panel (project panel)
    QStandardItemModel model;
    ProjectViewItemModel::setup(&model);
    engine.rootContext()->setContextProperty("ProjectViewItemModel", &model);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.loadFromModule("cfd_first_iteration", "Main");

    return app.exec();
}

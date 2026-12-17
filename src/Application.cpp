#include "Application.h"

#include <QFileInfo>
#include <QIcon>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QStandardItemModel>

#include <QVTKRenderWindowAdapter.h>
#include <string_view>

#include <vtkLogger.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkOutputWindow.h>

#include "CommandLine.h"
#include "ConfigManager.h"
#include "Logger.h"
#include "CurrentProject.h"
#include "ProjectManager.h"
#include "ProjectViewItemModel.h"
#include "CadView.h"
#include "FluidDomainController.h"
#include "SplitPlaneController.h"
#include "FileAssociation.h"
#include "ReadSTL.h"
#include "ShellRunner.h"
#include "SystemMemory.h"
#include "UpdateChecker.h"
#include "AnimationExport.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MeshWorkflow.h"
#include "cfdengine/MonitorView.h"
#include "cfdengine/PhysicsSetup.h"
#include "cfdengine/SimulationRunner.h"
#include "cfdengine/ResultsView.h"
#include "cfdengine/history/History.h"

Application::Application(int argc, char *argv[])
    : m_app(nullptr), m_engine(nullptr) {
  setupGraphicsApi();

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
  QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif

  // The same look everywhere: the default style differs per platform
  if (!qEnvironmentVariableIsSet("QT_QUICK_CONTROLS_STYLE"))
    qputenv("QT_QUICK_CONTROLS_STYLE", "Fusion");

  m_app = new QGuiApplication(argc, argv);

  m_app->setDesktopFileName("STORM");
  // The compact icon, drawn for small sizes, at each size it was made in
  QIcon icon;
  for (const int size : {16, 24, 32, 48, 64, 128, 256})
    icon.addFile(QStringLiteral(":/qt/qml/STORM/icons/icons/storm_png_icons/storm_icon_%1.png").arg(size), QSize(size, size));
  m_app->setWindowIcon(icon);

  m_engine = new QQmlApplicationEngine();

  // A new project and a geometry file on the command line, after Qt took its own options;
  // anything else is left alone here (STORM_CLI reads those)
  const CommandLine::Command command = CommandLine::parse(m_app->arguments().mid(1));
  if (command.kind == CommandLine::Command::Window) {
    m_startupError = CommandLine::windowProblem(command);
    if (m_startupError.isEmpty()) {
      if (!command.file.isEmpty())
        m_startupGeometry = QFileInfo(command.file).absoluteFilePath();
      if (!command.open.isEmpty())
        m_startupOpen = QFileInfo(command.open).absoluteFilePath();
      if (!command.project.isEmpty()) {
        const CommandLine::ProjectPath path = CommandLine::projectPath(command.project);
        m_startupProject = QVariantMap{{"parent", path.parent},
                                       {"name", path.name},
                                       {"meshProcessors", qMax(1, command.meshProcessors)},
                                       {"solverProcessors", qMax(1, command.solverProcessors)}};
      }
    }
  }

  registerQmlTypes();
  setupQmlEngine();
}

Application::~Application() {
  delete m_engine;
  delete m_app;
}

int Application::run() {
  if (!m_app) {
    return -1;
  }
  return m_app->exec();
}

namespace {

// VTK's own messages to stderr only. Its default on Windows is a window of its own,
// which opens on the first error (an STL VTK cannot read) and waits there, Not Responding;
// what went wrong is reported in the Console by STORM
class StdErrOutputWindow : public vtkOutputWindow {
public:
  static StdErrOutputWindow *New();
  vtkTypeMacro(StdErrOutputWindow, vtkOutputWindow);
  // VTK's OpenFOAM reader does not know #eval and #calc, which the fields STORM writes in
  // 0/ use for parameters: it leaves that field out at time 0, and nothing is wrong
  void DisplayErrorText(const char *text) override {
    const std::string_view message(text);
    if (message.find("Unsupported directive eval") == std::string_view::npos &&
        message.find("Unsupported directive calc") == std::string_view::npos)
      vtkOutputWindow::DisplayErrorText(text);
  }
};
vtkStandardNewMacro(StdErrOutputWindow);

} // namespace

void Application::setupGraphicsApi() {
  vtkNew<StdErrOutputWindow> output;
  output->SetDisplayModeToAlwaysStdErr();
  vtkOutputWindow::SetInstance(output);
  // The same messages once more, past the window above
  vtkLogger::SetStderrVerbosity(vtkLogger::VERBOSITY_OFF);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
  QQuickWindow::setSceneGraphBackend(QSGRendererInterface::OpenGLRhi);
#else
  QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGLRhi);
#endif
  QSurfaceFormat::setDefaultFormat(QVTKRenderWindowAdapter::defaultFormat());
}

void Application::registerQmlTypes() {
  // Register CurrentProject as a singleton
  qmlRegisterSingletonInstance("AppConfig", 1, 0, "AppProject",
                               &CurrentProject::instance());

  qmlRegisterSingletonInstance("AppConfig", 1, 0, "ProjectManager",
                               &ProjectManager::instance());

  qmlRegisterSingletonType<ShellRunner>(
      "ShellRunner", 1, 0, "ShellRunner",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *runner = new ShellRunner(engine);
        // Route application log messages into the Console widget
        QObject::connect(&Logger::instance(), &Logger::messageLogged, runner,
                         &ShellRunner::appendLog);
        return runner;
      });

  qmlRegisterSingletonType<FoamJobRunner>(
      "FoamJobRunner", 1, 0, "FoamJobRunner",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *runner = new FoamJobRunner(engine);
        // Jobs run in the OpenFOAM chosen in Preferences
        auto *config =
            engine->singletonInstance<ConfigManager *>("AppConfig", "ConfigManager");
        runner->setFoamBashrc(config->activeOpenFoamPath());
        QObject::connect(config, &ConfigManager::activeOpenFoamPathChanged, runner,
                         [runner, config] {
                           runner->setFoamBashrc(config->activeOpenFoamPath());
                         });
        // Job output goes to the Console widget
        auto *shell = engine->singletonInstance<ShellRunner *>("ShellRunner", "ShellRunner");
        QObject::connect(runner, &FoamJobRunner::outputReceived, shell,
                         &ShellRunner::appendLog);
        return runner;
      });

  qmlRegisterSingletonType<MeshWorkflow>(
      "MeshWorkflow", 1, 0, "MeshWorkflow",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *runner =
            engine->singletonInstance<FoamJobRunner *>("FoamJobRunner", "FoamJobRunner");
        auto *workflow = new MeshWorkflow(&ProjectManager::instance(), runner, engine);
        // Whether cfMesh can be the meshing method follows the OpenFOAM in use
        auto *config =
            engine->singletonInstance<ConfigManager *>("AppConfig", "ConfigManager");
        // So do the mesh converters Import Mesh offers
        workflow->setCfMeshAvailable(config->cfMeshAvailable());
        workflow->setInstallation(config->activeOpenFoamPath());
        QObject::connect(config, &ConfigManager::activeOpenFoamPathChanged, workflow,
                         [workflow, config] {
                           workflow->setCfMeshAvailable(config->cfMeshAvailable());
                           workflow->setInstallation(config->activeOpenFoamPath());
                         });
        // The undo history: every operation of the Geometry and Meshing tabs, and the
        // commands they ran, for Export for HPC. QML reaches it as the History singleton.
        auto *history = new History(&ProjectManager::instance(), runner, engine);
        workflow->setHistory(history);
        ProjectManager::instance().setHistory(history);
        history->setBlocker([workflow] {
          return workflow->isBusy() ? QObject::tr("Wait for the current step to finish.") : QString();
        });
        // Before QML's own handler, which reloads the view
        QObject::connect(history, &History::undone, workflow, &MeshWorkflow::reloadAfterUndo);
        QObject::connect(workflow, &MeshWorkflow::availabilityChanged, history, &History::changed);
        return workflow;
      });

  qmlRegisterSingletonType<History>(
      "History", 1, 0, "History",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *workflow = engine->singletonInstance<MeshWorkflow *>("MeshWorkflow", "MeshWorkflow");
        return workflow->history();
      });

  // The saved times, and ParaView
  qmlRegisterSingletonType<ResultsView>(
      "Results", 1, 0, "Results",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *results = new ResultsView(&ProjectManager::instance(), engine);
        auto *config = engine->singletonInstance<ConfigManager *>("AppConfig", "ConfigManager");
        results->setParaviewPath(config->paraviewPath());
        QObject::connect(config, &ConfigManager::paraviewPathChanged, results,
                         [results, config] { results->setParaviewPath(config->paraviewPath()); });
        auto *simulation = engine->singletonInstance<SimulationRunner *>("Simulation", "Simulation");
        QObject::connect(simulation, &SimulationRunner::resultsChanged, results, &ResultsView::refresh);
        return results;
      });

  // Writing and running the solver's case
  qmlRegisterSingletonType<SimulationRunner>(
      "Simulation", 1, 0, "Simulation",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *runner = engine->singletonInstance<FoamJobRunner *>("FoamJobRunner", "FoamJobRunner");
        auto *workflow = engine->singletonInstance<MeshWorkflow *>("MeshWorkflow", "MeshWorkflow");
        auto *simulation = new SimulationRunner(&ProjectManager::instance(), runner, workflow->history(), engine);
        simulation->setAutoSync(true);
        // Undo waits for a run, as it does for meshing
        workflow->history()->setBlocker([workflow, simulation] {
          if (workflow->isBusy())
            return QObject::tr("Wait for the current step to finish.");
          return simulation->isRunning() ? QObject::tr("Wait for the run to finish, or stop it.") : QString();
        });
        return simulation;
      });

  qmlRegisterSingletonType<PhysicsSetup>(
      "PhysicsSetup", 1, 0, "PhysicsSetup",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *physics = new PhysicsSetup(&ProjectManager::instance(), engine);
        // The case's patches follow the mesh: when one is made, and when a project opens
        auto *workflow = engine->singletonInstance<MeshWorkflow *>("MeshWorkflow", "MeshWorkflow");
        const auto sync = [physics, workflow] {
          // A split mesh's regions, each with its patches; else the one mesh's patches
          const QVariantList regions = workflow->meshRegionPatches();
          if (!regions.isEmpty()) {
            physics->syncRegions(regions, workflow->patchTypes());
            return;
          }
          const QStringList names = workflow->meshPatchNames();
          if (!names.isEmpty())
            physics->syncPatches(names, workflow->patchTypes());
        };
        QObject::connect(workflow, &MeshWorkflow::meshReady, physics, sync);
        // A patch renamed in the mesh keeps its role and conditions
        QObject::connect(workflow, &MeshWorkflow::meshPatchRenamed, physics, &PhysicsSetup::followPatchRename);
        QObject::connect(&ProjectManager::instance(), &ProjectManager::projectOpened, physics, sync);
        sync();
        // Which monitors exist depends on the OpenFOAM in use
        auto *config = engine->singletonInstance<ConfigManager *>("AppConfig", "ConfigManager");
        physics->setInstallation(config->activeOpenFoamPath());
        QObject::connect(config, &ConfigManager::activeOpenFoamPathChanged, physics,
                         [physics, config] { physics->setInstallation(config->activeOpenFoamPath()); });
        return physics;
      });

  // The run-time monitors and what they recorded, for the Run tab's graphs
  qmlRegisterSingletonType<MonitorView>(
      "Monitors", 1, 0, "Monitors",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *physics = engine->singletonInstance<PhysicsSetup *>("PhysicsSetup", "PhysicsSetup");
        auto *simulation = engine->singletonInstance<SimulationRunner *>("Simulation", "Simulation");
        return new MonitorView(&ProjectManager::instance(), physics, simulation, engine);
      });

  qmlRegisterSingletonType<ConfigManager>(
      "AppConfig", 1, 0, "ConfigManager",
      [](QQmlEngine *engine, QJSEngine *scriptEngine) -> QObject * {
        Q_UNUSED(engine)
        Q_UNUSED(scriptEngine)
        auto *config = new ConfigManager();
        const auto remember = [config] { config->addRecentProject(ProjectManager::instance().filePath()); };
        QObject::connect(&ProjectManager::instance(), &ProjectManager::projectOpened, config, remember);
        QObject::connect(&ProjectManager::instance(), &ProjectManager::projectSaved, config, remember);
        return config;
      });
  // The status line's memory
  // Postprocessing's Export Animation: frames of the view, and a video of them
  qmlRegisterSingletonType<AnimationExport>(
      "Animation", 1, 0, "Animation", [](QQmlEngine *engine, QJSEngine *) -> QObject * { return new AnimationExport(engine); });
  qmlRegisterSingletonType<UpdateChecker>(
      "Updates", 1, 0, "Updates", [](QQmlEngine *engine, QJSEngine *) -> QObject * { return new UpdateChecker(engine); });
  qmlRegisterSingletonType<SystemMemory>(
      "SystemMemory", 1, 0, "SystemMemory",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * { return new SystemMemory(3000, engine); });
  qmlRegisterSingletonType<ReadSTL>(
      "ReadSTL", 1, 0, "ReadSTL",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        return new ReadSTL(engine);
      });
  // The project's CAD in the view, and Geometry's Fluid Domain section, which reads its
  // part through the same cache
  qmlRegisterSingletonType<CadView>(
      "CadGeometry", 1, 0, "CadGeometry",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *view = new CadView(engine);
        view->setProject(&ProjectManager::instance());
        return view;
      });
  qmlRegisterSingletonType<FluidDomainController>(
      "FluidDomain", 1, 0, "FluidDomain",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *fluid = new FluidDomainController(engine);
        fluid->setProject(&ProjectManager::instance());
        fluid->setCadView(engine->singletonInstance<CadView *>("CadGeometry", "CadGeometry"));
        // A new or other project has none of the part
        QObject::connect(&ProjectManager::instance(), &ProjectManager::projectOpened, fluid, &FluidDomainController::close);
        return fluid;
      });
  // Opening .storm files with STORM (Preferences); a registration for an AppImage that has
  // moved since follows it
  qmlRegisterSingletonType<FileAssociation>(
      "FileAssociation", 1, 0, "FileAssociation", [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        auto *association = new FileAssociation(
            {}, QStringLiteral(":/qt/qml/STORM/icons/icons/storm_png_icons/storm_icon_256.png"), engine);
        QObject::connect(association, &FileAssociation::errorOccurred, [](const QString &message) { Logger::error(message); });
        association->followLauncher();
        return association;
      });
  // Geometry's Split by Plane section: the plane in the view
  qmlRegisterSingletonType<SplitPlaneController>(
      "SplitPlane", 1, 0, "SplitPlane",
      [](QQmlEngine *engine, QJSEngine *) -> QObject * { return new SplitPlaneController(engine); });
}

void Application::setupQmlEngine() {
  // Project view item on left panel (project panel)
  QStandardItemModel *model = new QStandardItemModel(m_engine);
  ProjectViewItemModel::setup(model);
  m_engine->rootContext()->setContextProperty("ProjectViewItemModel", model);
  // The project to create ({parent, name, meshProcessors, solverProcessors}, or empty), the file to import into it or the
  // next project, or why they cannot be (Main.qml)
  m_engine->rootContext()->setContextProperty("startupGeometry", m_startupGeometry);
  m_engine->rootContext()->setContextProperty("startupProject", m_startupProject);
  m_engine->rootContext()->setContextProperty("startupError", m_startupError);
  m_engine->rootContext()->setContextProperty("startupOpen", m_startupOpen);

  QObject::connect(
      m_engine, &QQmlApplicationEngine::objectCreationFailed, m_app,
      []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

  m_engine->loadFromModule("STORM", "Main");
}

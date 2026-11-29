#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>

#include "CommandLine.h"
#include "cfdengine/GeometryConverter.h"

using CommandLine::Command;

namespace {

struct Result {
  int code;
  QString out;
  QString err;
};

Result runWith(const QStringList &arguments) {
  QString out, err;
  QTextStream outStream(&out), errStream(&err);
  const int code = CommandLine::run(CommandLine::parse(arguments), outStream, errStream);
  return {code, out, err};
}

QString touch(const QTemporaryDir &dir, const QString &name) {
  const QString path = dir.filePath(name);
  QFile file(path);
  EXPECT_TRUE(file.open(QIODevice::WriteOnly));
  file.write("solid x\nendsolid x\n");
  return path;
}

} // namespace

TEST(CommandLineTest, OnlyOneOrTrueAsksForTheCommandLine) {
  EXPECT_TRUE(CommandLine::requested("1"));
  EXPECT_TRUE(CommandLine::requested("true"));
  EXPECT_TRUE(CommandLine::requested("TRUE"));
  EXPECT_TRUE(CommandLine::requested(" True\n"));
  EXPECT_FALSE(CommandLine::requested(""));
  EXPECT_FALSE(CommandLine::requested("0"));
  EXPECT_FALSE(CommandLine::requested("false"));
  EXPECT_FALSE(CommandLine::requested("yes"));
}

TEST(CommandLineTest, VersionIsTheAboutDialogs) {
  // CMake reads it from qml/AboutDialog.qml, as the release workflow does
  EXPECT_TRUE(QRegularExpression("^\\d+\\.\\d+(\\.\\d+)?$").match(CommandLine::version()).hasMatch())
      << CommandLine::version().toStdString();
  for (const QString &option : {QStringLiteral("--version"), QStringLiteral("-v")}) {
    const Result r = runWith({option});
    EXPECT_EQ(r.code, 0);
    EXPECT_EQ(r.out, "STORM " + CommandLine::version() + "\n");
    EXPECT_TRUE(r.err.isEmpty());
  }
}

TEST(CommandLineTest, HelpListsTheOptions) {
  for (const QString &option : {QStringLiteral("--help"), QStringLiteral("-h")}) {
    const Result r = runWith({option});
    EXPECT_EQ(r.code, 0);
    EXPECT_TRUE(r.out.contains("--help"));
    EXPECT_TRUE(r.out.contains("--version"));
    EXPECT_TRUE(r.out.contains("--open <file>"));
    EXPECT_TRUE(r.out.contains("--new <folder>"));
    EXPECT_TRUE(r.out.contains("--processors <n>"));
    EXPECT_TRUE(r.out.contains("--mesh-processors <n>"));
    EXPECT_TRUE(r.out.contains("--solver-processors <n>"));
    EXPECT_TRUE(r.out.contains("STORM_CLI"));
    EXPECT_EQ(r.out.contains("STEP"), GeometryConverter::stepSupported());
    EXPECT_TRUE(r.err.isEmpty());
  }
}

TEST(CommandLineTest, NothingOrAnythingElseIsAMistake) {
  const Result none = runWith({});
  EXPECT_EQ(none.code, 2);
  EXPECT_TRUE(none.out.isEmpty());
  EXPECT_EQ(none.err, CommandLine::helpText());

  const Result unknown = runWith({"--mesh"});
  EXPECT_EQ(unknown.code, 2);
  EXPECT_TRUE(unknown.out.isEmpty());
  EXPECT_TRUE(unknown.err.contains("unknown option: --mesh"));

  const Result two = runWith({"--version", "--help"});
  EXPECT_EQ(two.code, 2);
  EXPECT_TRUE(two.out.isEmpty());

  for (const QStringList &arguments :
       {QStringList{"--open"}, QStringList{"--open="}, QStringList{"--new"}, QStringList{"--new="},
        QStringList{"--open", "a.stl", "b.stl"}, QStringList{"a.stl", "b.stl"},
        QStringList{"--new", "a", "--new", "b"}, QStringList{"--new", "a", "--help"},
        QStringList{"--new", "a", "--mesh"}})
    EXPECT_EQ(CommandLine::parse(arguments).kind, Command::Error) << arguments.join(' ').toStdString();
}

TEST(CommandLineTest, AFileIsOpenedInEveryForm) {
  for (const QStringList &arguments : {QStringList{"--open", "part.stl"}, QStringList{"-o", "part.stl"},
                                       QStringList{"--open=part.stl"}, QStringList{"part.stl"}}) {
    const Command command = CommandLine::parse(arguments);
    EXPECT_EQ(command.kind, Command::Window) << arguments.join(' ').toStdString();
    EXPECT_EQ(command.file, "part.stl");
    EXPECT_TRUE(command.project.isEmpty());
  }
  // Without the window, there is nothing to open it in
  EXPECT_EQ(runWith({"part.stl"}).code, 2);
}

TEST(CommandLineTest, AProjectFileIsOpenedNotImported) {
  for (const QStringList &arguments :
       {QStringList{"--open", "wing/wing.storm"}, QStringList{"-o", "wing/wing.storm"},
        QStringList{"--open=wing/wing.storm"}, QStringList{"wing/wing.storm"}, QStringList{"wing/wing.STORM"}}) {
    const Command command = CommandLine::parse(arguments);
    EXPECT_EQ(command.kind, Command::Window) << arguments.join(' ').toStdString();
    EXPECT_EQ(command.open.toLower(), "wing/wing.storm");
    EXPECT_TRUE(command.file.isEmpty());
    EXPECT_TRUE(command.project.isEmpty());
  }
  // Alone: not with a new project, its process counts, or a second file
  for (const QStringList &arguments :
       {QStringList{"wing/wing.storm", "--new", "dir/wing"}, QStringList{"wing/wing.storm", "-p", "4"},
        QStringList{"wing/wing.storm", "part.stl"}})
    EXPECT_EQ(CommandLine::parse(arguments).kind, Command::Error) << arguments.join(' ').toStdString();

  QTemporaryDir dir;
  const QString project = dir.filePath("wing.storm");
  QFile file(project);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(R"({"name": "wing", "solver": "", "caseDirectory": "case"})");
  file.close();
  EXPECT_TRUE(CommandLine::windowProblem(CommandLine::parse({project})).isEmpty());
  // The case's empty marker is no project, and a missing one is said so
  QFile marker(dir.filePath("case.foam"));
  ASSERT_TRUE(marker.open(QIODevice::WriteOnly));
  marker.close();
  EXPECT_TRUE(CommandLine::projectFileProblem(dir.filePath("case.foam")).contains("not a STORM project file"));
  EXPECT_TRUE(CommandLine::projectFileProblem(dir.filePath("none.storm")).contains("does not exist"));
  // A project from before .storm opens too
  EXPECT_EQ(CommandLine::parse({"wing/wing.foam"}).open, QStringLiteral("wing/wing.foam"));
}

TEST(CommandLineTest, OnlyGeometryTheWindowCanImportIsAccepted) {
  QTemporaryDir dir;
  EXPECT_TRUE(CommandLine::geometryFileProblem(touch(dir, "part.stl")).isEmpty());
  EXPECT_TRUE(CommandLine::geometryFileProblem(touch(dir, "PART.STL")).isEmpty());
  EXPECT_TRUE(CommandLine::geometryFileProblem(touch(dir, "part.obj")).isEmpty());
  EXPECT_EQ(CommandLine::geometryFileProblem(touch(dir, "part.step")).isEmpty(), GeometryConverter::stepSupported());
  EXPECT_EQ(CommandLine::geometryFileProblem(touch(dir, "part.stp")).isEmpty(), GeometryConverter::stepSupported());

  EXPECT_TRUE(CommandLine::geometryFileProblem(touch(dir, "part.msh")).contains("not an STL"));
  EXPECT_TRUE(CommandLine::geometryFileProblem(dir.filePath("missing.stl")).contains("does not exist"));
  EXPECT_TRUE(CommandLine::geometryFileProblem(dir.path()).contains("not a readable file"));
}

TEST(CommandLineTest, ANewProjectComesWithOrWithoutAFile) {
  for (const QStringList &arguments :
       {QStringList{"--new", "dir/wing", "wing.stl"}, QStringList{"wing.stl", "-n", "dir/wing"},
        QStringList{"--new=dir/wing", "--open=wing.stl"}, QStringList{"-o", "wing.stl", "--new", "dir/wing"}}) {
    const Command command = CommandLine::parse(arguments);
    EXPECT_EQ(command.kind, Command::Window) << arguments.join(' ').toStdString();
    EXPECT_EQ(command.project, "dir/wing");
    EXPECT_EQ(command.file, "wing.stl");
  }
  const Command alone = CommandLine::parse({"--new", "dir/wing"});
  EXPECT_EQ(alone.kind, Command::Window);
  EXPECT_EQ(alone.project, "dir/wing");
  EXPECT_TRUE(alone.file.isEmpty());

  // Relative to where it was started, and a trailing slash still names it
  const CommandLine::ProjectPath path = CommandLine::projectPath("dir/wing/");
  EXPECT_EQ(path.parent, QDir::current().absoluteFilePath("dir"));
  EXPECT_EQ(path.name, "wing");
}

TEST(CommandLineTest, TheWindowIsOnlyAskedForWhatItCanDo) {
  QTemporaryDir dir;
  const QString stl = touch(dir, "wing.stl");
  const auto problem = [](const QStringList &arguments) {
    return CommandLine::windowProblem(CommandLine::parse(arguments));
  };
  EXPECT_TRUE(problem({"--new", dir.filePath("wing"), stl}).isEmpty());
  EXPECT_TRUE(problem({"--new", dir.filePath("wing")}).isEmpty());

  // newProject's own refusals
  EXPECT_TRUE(problem({"--new", dir.filePath("wing.stl")}).contains("Already exists"));
  EXPECT_TRUE(problem({"--new", dir.filePath("missing/wing")}).contains("Directory does not exist"));
  EXPECT_TRUE(problem({"--new", dir.filePath("my wing")}).contains("Project names"));

  // Both are said at once
  const QString both = problem({"--new", dir.filePath("missing/wing"), dir.filePath("none.stl")});
  EXPECT_TRUE(both.contains("does not exist: "));
  EXPECT_TRUE(both.contains("none.stl does not exist"));
}

TEST(CommandLineTest, ProcessorCountsGoWithANewProject) {
  const auto counts = [](const QStringList &arguments) {
    const Command command = CommandLine::parse(arguments);
    EXPECT_EQ(command.kind, Command::Window) << arguments.join(' ').toStdString() << ": "
                                             << command.error.toStdString();
    return std::make_pair(command.meshProcessors, command.solverProcessors);
  };
  // Not given: 0, which the window takes as 1
  EXPECT_EQ(counts({"--new", "wing"}), std::make_pair(0, 0));
  EXPECT_EQ(counts({"--new", "wing", "-p", "8"}), std::make_pair(8, 8));
  EXPECT_EQ(counts({"--processors=8", "--new=wing"}), std::make_pair(8, 8));
  EXPECT_EQ(counts({"--new", "wing", "--mesh-processors", "6"}), std::make_pair(6, 0));
  EXPECT_EQ(counts({"--new", "wing", "--solver-processors=2"}), std::make_pair(0, 2));
  // The particular one wins over the one for both, in either order
  EXPECT_EQ(counts({"--new", "wing", "--solver-processors", "2", "-p", "8"}), std::make_pair(8, 2));
  EXPECT_EQ(counts({"-p", "8", "--mesh-processors", "1", "--new", "wing", "wing.stl"}), std::make_pair(1, 8));

  for (const QStringList &arguments :
       {QStringList{"-p", "4"}, QStringList{"wing.stl", "--solver-processors", "4"},
        QStringList{"--new", "wing", "-p", "0"}, QStringList{"--new", "wing", "-p", "-2"},
        QStringList{"--new", "wing", "-p", "four"}, QStringList{"--new", "wing", "-p", "2.5"},
        QStringList{"--new", "wing", "-p"}, QStringList{"--new", "wing", "-p", "2", "-p", "4"}})
    EXPECT_EQ(CommandLine::parse(arguments).kind, Command::Error) << arguments.join(' ').toStdString();
  EXPECT_TRUE(CommandLine::parse({"-p", "4"}).error.contains("--new"));
  EXPECT_TRUE(CommandLine::parse({"--new", "wing", "-p", "0"}).error.contains("whole number from 1"));
}

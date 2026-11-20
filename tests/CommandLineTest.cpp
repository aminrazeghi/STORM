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
    EXPECT_EQ(r.out, "Ryujin " + CommandLine::version() + "\n");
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
    EXPECT_TRUE(r.out.contains("RYUJIN_CLI"));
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

  EXPECT_EQ(CommandLine::parse({"--open"}).kind, Command::Error);
  EXPECT_EQ(CommandLine::parse({"--open="}).kind, Command::Error);
  EXPECT_EQ(CommandLine::parse({"--open", "a.stl", "b.stl"}).kind, Command::Error);
  EXPECT_EQ(CommandLine::parse({"a.stl", "b.stl"}).kind, Command::Error);
}

TEST(CommandLineTest, AFileIsOpenedInEveryForm) {
  for (const QStringList &arguments : {QStringList{"--open", "part.stl"}, QStringList{"-o", "part.stl"},
                                       QStringList{"--open=part.stl"}, QStringList{"part.stl"}}) {
    const Command command = CommandLine::parse(arguments);
    EXPECT_EQ(command.kind, Command::Open) << arguments.join(' ').toStdString();
    EXPECT_EQ(command.file, "part.stl");
  }
  // Without the window, there is nothing to open it in
  EXPECT_EQ(runWith({"part.stl"}).code, 2);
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

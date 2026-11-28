#include "ProjectManager.h"
#include "cfdengine/ResultsView.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QThread>
#include <QTemporaryDir>

#include <gtest/gtest.h>

TEST(ResultsViewTest, TheSavedTimesAreReadInOrderAndParaViewIsFoundOrNot) {
  QTemporaryDir dir;
  ProjectManager project;
  ASSERT_TRUE(project.newProject(dir.path(), "run", "simpleFoam"));
  ResultsView results(&project);
  QDir caseDirectory(project.caseDirectory());
  EXPECT_FALSE(results.hasResults());

  for (const char *time : {"0", "100", "20", "0.005", "1e-03"})
    caseDirectory.mkpath(time);
  caseDirectory.mkpath("postProcessing");
  results.refresh();
  EXPECT_EQ(results.times(), (QStringList{"0", "1e-03", "0.005", "20", "100"}));
  EXPECT_TRUE(results.hasResults());

  // Decomposed and not reconstructed: from processor0
  for (const char *time : {"100", "20", "0.005", "1e-03"})
    QDir(caseDirectory.filePath(time)).removeRecursively();
  caseDirectory.mkpath("processor0/0");
  caseDirectory.mkpath("processor0/50");
  results.refresh();
  EXPECT_EQ(results.times(), (QStringList{"0", "50"}));
  EXPECT_TRUE(ResultsView::readsDecomposed(caseDirectory.path()));

  // A parallel run stopped before reconstructPar: the mesh blockMesh made stays in
  // constant/ with time 0 alone, and the results are still processor0's
  caseDirectory.mkpath("constant/polyMesh");
  QFile boundary(caseDirectory.filePath("constant/polyMesh/boundary"));
  ASSERT_TRUE(boundary.open(QIODevice::WriteOnly));
  boundary.close();
  results.refresh();
  EXPECT_EQ(results.times(), (QStringList{"0", "50"}));
  EXPECT_TRUE(ResultsView::readsDecomposed(caseDirectory.path()));
  // Reconstructed: the case's own
  caseDirectory.mkpath("50");
  EXPECT_FALSE(ResultsView::readsDecomposed(caseDirectory.path()));
  caseDirectory.mkpath("60");
  results.refresh();
  EXPECT_EQ(results.times(), (QStringList{"0", "50", "60"}));
  QDir(caseDirectory.filePath("50")).removeRecursively();
  QDir(caseDirectory.filePath("60")).removeRecursively();

  // Neither the path set nor PATH has one
  const QByteArray path = qgetenv("PATH");
  qputenv("PATH", dir.filePath("empty").toUtf8());
  results.setParaviewPath(dir.filePath("no/such/paraview"));
  EXPECT_FALSE(results.paraviewProblem().isEmpty());
  EXPECT_FALSE(results.openInParaView());
  qputenv("PATH", path);
}

TEST(ResultsViewTest, ParaViewStartsFromAPathWithItsNewlineOrFromPathWithoutStormsStyle) {
  QTemporaryDir dir;
  ProjectManager project;
  ASSERT_TRUE(project.newProject(dir.path(), "run", "simpleFoam"));
  ResultsView results(&project);
  // A ParaView that records what it was given and whether STORM's style reached it
  QDir().mkpath(dir.filePath("bin"));
  const QString paraview = dir.filePath("bin/paraview");
  QFile script(paraview);
  ASSERT_TRUE(script.open(QIODevice::WriteOnly));
  script.write(QString("#!/bin/sh\necho \"$1 style=$QT_QUICK_CONTROLS_STYLE\" >> '%1'\n").arg(dir.filePath("opened")).toUtf8());
  script.close();
  script.setPermissions(script.permissions() | QFileDevice::ExeOwner);
  const auto opened = [&](int lines) {
    QDeadlineTimer deadline(5000);
    QStringList read;
    while (!deadline.hasExpired()) {
      QFile file(dir.filePath("opened"));
      if (file.open(QIODevice::ReadOnly))
        read = QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts);
      if (read.size() >= lines)
        break;
      QThread::msleep(20);
    }
    return read;
  };
  qputenv("QT_QUICK_CONTROLS_STYLE", "Fusion");
  const QString marker = QDir(project.caseDirectory()).filePath("case.foam");

  // As pasted from `which paraview`
  results.setParaviewPath(paraview + "\n");
  EXPECT_EQ(results.paraviewProblem(), "");
  EXPECT_TRUE(results.openInParaView());
  EXPECT_EQ(opened(1), (QStringList{marker + " style="}));

  // A path that no longer works falls back to PATH
  const QByteArray path = qgetenv("PATH");
  qputenv("PATH", dir.filePath("bin").toUtf8());
  results.setParaviewPath(dir.filePath("moved/paraview"));
  EXPECT_EQ(results.paraviewProgram(), paraview);
  EXPECT_TRUE(results.openInParaView());
  EXPECT_EQ(opened(2).size(), 2);
  qputenv("PATH", path);
  qunsetenv("QT_QUICK_CONTROLS_STYLE");
}

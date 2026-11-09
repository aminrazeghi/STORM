#include "ProjectManager.h"
#include "cfdengine/ResultsView.h"

#include <QDir>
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

  results.setParaviewPath(dir.filePath("no/such/paraview"));
  EXPECT_FALSE(results.paraviewProblem().isEmpty());
  EXPECT_FALSE(results.openInParaView());
}

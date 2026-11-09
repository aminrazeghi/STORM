#include "SolverCases.h"

#include "cfdengine/solvers/ICaseLayout.h"

#include <QDirIterator>
#include <QRegularExpression>

#include <gtest/gtest.h>

TEST(CaseLayoutTest, OneRegionKeepsOpenFoamsPathsAndSeveralHaveADirectoryEach) {
  const auto single = ICaseLayout::create("singleRegion");
  EXPECT_FALSE(single->multiRegion());
  EXPECT_EQ(single->pathFor("constant/turbulenceProperties", "fluid"), QStringLiteral("constant/turbulenceProperties"));
  EXPECT_EQ(single->pathFor(CaseFile::field("U"), "fluid"), QStringLiteral("0/U"));

  const auto multi = ICaseLayout::create("multiRegion");
  EXPECT_TRUE(multi->multiRegion());
  EXPECT_EQ(multi->pathFor("constant/thermophysicalProperties", "heater"), QStringLiteral("constant/heater/thermophysicalProperties"));
  EXPECT_EQ(multi->pathFor(CaseFile::field("T"), "fluid"), QStringLiteral("0/fluid/T"));
  EXPECT_EQ(multi->pathFor(CaseFile::fvSolution(), "fluid"), QStringLiteral("system/fluid/fvSolution"));
  // Files of the case as a whole
  EXPECT_EQ(multi->pathFor("constant/regionProperties"), QStringLiteral("constant/regionProperties"));
  EXPECT_EQ(multi->pathFor(CaseFile::controlDict()), QStringLiteral("system/controlDict"));
  EXPECT_EQ(CaseFile::location("constant/heater/g"), QStringLiteral("constant"));
}

// Every writer asks the layout where a file goes: only the layouts and the fork adapter,
// whose names are logical paths, may spell one out in code
TEST(CaseLayoutTest, NoWriterBuildsACasePathItself) {
  static const QRegularExpression kCasePath(QStringLiteral(R"re("(0|constant|system)/)re"));
  const QStringList allowed = {"ICaseLayout.h", "CaseLayouts.h", "CaseLayouts.cpp", "ForkAdapter.h", "ForkAdapter.cpp"};
  QStringList offenders;
  int files = 0;
  QDirIterator it(QStringLiteral(RYUJIN_SOLVERS_DIR), {"*.h", "*.cpp"}, QDir::Files, QDirIterator::Subdirectories);
  while (it.hasNext()) {
    const QString path = it.next();
    ++files;
    if (allowed.contains(QFileInfo(path).fileName()))
      continue;
    const QStringList lines = QString::fromUtf8(cases::readFile(path)).split('\n');
    for (int i = 0; i < lines.size(); ++i) {
      // Comments may name a path to explain one
      const QString code = lines[i].trimmed();
      if (code.startsWith(QLatin1String("//")) || code.startsWith(QLatin1Char('*')) || code.startsWith(QLatin1String("/*")))
        continue;
      if (kCasePath.match(lines[i].section(QStringLiteral("//"), 0, 0)).hasMatch())
        offenders << QStringLiteral("%1:%2: %3").arg(QFileInfo(path).fileName()).arg(i + 1).arg(lines[i].trimmed());
    }
  }
  EXPECT_GT(files, 30);
  EXPECT_TRUE(offenders.isEmpty()) << offenders.join('\n').toStdString();
}

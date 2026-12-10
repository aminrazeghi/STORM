#include <gtest/gtest.h>

#include <QDir>
#include <QFile>

#include "cfdengine/CadOrientation.h"

using namespace CadOrientation;

namespace {

QString header(const QString &preprocessor, const QString &originating) {
  return QStringLiteral("ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION(('a part'),'2;1');\n"
                        "FILE_NAME('part.step','2026-01-01T00:00:00',('Someone'),('A ''company'''),\n  '%1',\n  '%2','');\n"
                        "FILE_SCHEMA(('AUTOMOTIVE_DESIGN'));\nENDSEC;\n")
      .arg(preprocessor, originating);
}

// Where a rotation takes a point
std::array<double, 3> apply(const Rotation &r, double x, double y, double z) {
  return {r[0] * x + r[1] * y + r[2] * z, r[3] * x + r[4] * y + r[5] * z, r[6] * x + r[7] * y + r[8] * z};
}

} // namespace

TEST(CadOrientationTest, TheProgramAndItsUpComeFromTheHeader) {
  struct Case {
    const char *preprocessor, *originating, *software, *up;
  };
  const Case cases[] = {
      {"SwSTEP 2.0", "SolidWorks 2023", "SolidWorks", "+y"},
      {"SwSTEP 2.0", "", "SolidWorks", "+y"},
      {"Autodesk Inventor 2024", "Autodesk Inventor 2024", "Autodesk Inventor", "+y"},
      {"CREO PARAMETRIC BY PTC INC, 2011", "CREO PARAMETRIC BY PTC INC, 2011", "Creo", "+y"},
      {"Pro/ENGINEER by Parametric Technology Corporation, 2008180", "", "Creo", "+y"},
      // Onshape's text names PTC too; its export may write y or z up, so its up is not known
      {"ONSHAPE BY PTC INC, 1.207", "ONSHAPE BY PTC INC, 1.207", "Onshape", ""},
      {"Open CASCADE STEP processor 7.8", "FreeCAD", "FreeCAD", "+z"},
      {"Open CASCADE STEP processor 7.9", "", "Open CASCADE", "+z"},
      {"CATIA Version 5 Release 31", "CATIA V5", "CATIA", "+z"},
      {"Solid Edge 2024", "Solid Edge", "Solid Edge", "+z"},
      {"NX 2206", "NX", "Siemens NX", "+z"},
      // Fusion's up is a preference, and Autodesk's translator names no program
      {"Autodesk Translation Framework v12.13.0.1", "Autodesk Translation Framework", "Autodesk (Fusion 360, Inventor, or AutoCAD)", ""},
      {"Fusion 360", "Fusion 360", "Fusion 360", ""},
      {"SolidCraft", "SolidCraft", "", ""},
  };
  for (const Case &c : cases) {
    const Origin origin = fromHeader(header(QString::fromUtf8(c.preprocessor), QString::fromUtf8(c.originating)));
    EXPECT_EQ(origin.software, QString::fromUtf8(c.software)) << c.preprocessor << " / " << c.originating;
    EXPECT_EQ(origin.up, QString::fromUtf8(c.up)) << c.preprocessor << " / " << c.originating;
  }
}

TEST(CadOrientationTest, CommentsQuotesAndLinesInTheHeaderAreRead) {
  const QString text = QStringLiteral("HEADER;\nFILE_NAME(/* name */ 'a, (b).step',\n/* time_stamp */ '2026',\n"
                                      "/* author */ ('x','y'),\n/* organization */ ('it''s'),\n"
                                      "/* preprocessor_version */ 'SwSTEP 2.0',\n/* originating_system */ 'SolidWorks 2022',\n"
                                      "/* authorisation */ '');\nENDSEC;");
  const Origin origin = fromHeader(text);
  EXPECT_EQ(origin.preprocessor, QStringLiteral("SwSTEP 2.0"));
  EXPECT_EQ(origin.originatingSystem, QStringLiteral("SolidWorks 2022"));
  EXPECT_EQ(origin.software, QStringLiteral("SolidWorks"));
  EXPECT_TRUE(fromHeader(QStringLiteral("HEADER;\nENDSEC;")).software.isEmpty());
}

TEST(CadOrientationTest, EachTurnTakesItsAxisUpAndKeepsTheFrontAlike) {
  for (const QString &axis : axes()) {
    const Rotation r = turnToZ(axis);
    const int sign = axis.startsWith(QLatin1Char('-')) ? -1 : 1;
    const int k = axis.at(1).unicode() - 'x';
    double v[3] = {0, 0, 0};
    v[k] = sign;
    const auto up = apply(r, v[0], v[1], v[2]);
    EXPECT_NEAR(up[0], 0, 1e-12) << axis.toStdString();
    EXPECT_NEAR(up[1], 0, 1e-12) << axis.toStdString();
    EXPECT_NEAR(up[2], 1, 1e-12) << axis.toStdString();
    EXPECT_EQ(upBefore(r), axis);
    // A proper rotation: no mirror image
    const double det = r[0] * (r[4] * r[8] - r[5] * r[7]) - r[1] * (r[3] * r[8] - r[5] * r[6]) + r[2] * (r[3] * r[7] - r[4] * r[6]);
    EXPECT_NEAR(det, 1, 1e-12) << axis.toStdString();
  }
  EXPECT_TRUE(isIdentity(turnToZ(QStringLiteral("+z"))));
  EXPECT_TRUE(isIdentity(turnToZ(QStringLiteral("up"))));
  // A y-up program's front looks along -z at +z; here the front looks along +y at -y
  const auto front = apply(turnToZ(QStringLiteral("+y")), 0, 0, 1);
  EXPECT_NEAR(front[1], -1, 1e-12);
  EXPECT_EQ(describe(QStringLiteral("-y")), QStringLiteral("−Y up"));
}

TEST(CadOrientationTest, TurnsComposeAndSayWhatWasUp) {
  // Turned from y up, then its x (as it is then) turned up: the file's x was up at first
  const Rotation first = turnToZ(QStringLiteral("+y"));
  const Rotation both = compose(turnToZ(QStringLiteral("+x")), first);
  EXPECT_EQ(upBefore(both), QStringLiteral("+x"));
  EXPECT_TRUE(isIdentity(compose(identity(), identity())));
  // Half a turn twice is none
  EXPECT_TRUE(isIdentity(compose(turnToZ(QStringLiteral("-z")), turnToZ(QStringLiteral("-z")))));
}

// The samples: an Onshape export, FreeCAD's enclosure, OCC's rect_slot, and Autodesk's
// translator (the globe valve, and the shell and tube, which is modelled z up): none turned
TEST(CadOrientationTest, TheSampleFilesAreNotTurned) {
  const QDir cad(QStringLiteral(STORM_TEST_CAD_DIR));
  const struct {
    const char *file, *software;
  } samples[] = {
      {"heatsink_enclosure.step", "FreeCAD"},
      {"620-04 Body - Part 1.step", "Onshape"},
      {"tube-heat-exchanger-shell-and-tube-1.snapshot.2.step", "Onshape"},
      {"rect_slot.step", "Open CASCADE"},
      {"globe_valve.step", "Autodesk (Fusion 360, Inventor, or AutoCAD)"},
      {"Shell and Tube Heat exchanger.step", "Autodesk (Fusion 360, Inventor, or AutoCAD)"},
  };
  for (const auto &sample : samples) {
    const QString path = cad.filePath(QString::fromUtf8(sample.file));
    if (!QFile::exists(path))
      continue;
    const Origin origin = detect(path);
    EXPECT_EQ(origin.software, QString::fromUtf8(sample.software)) << sample.file;
    EXPECT_TRUE(origin.up.isEmpty() || origin.up == QLatin1String("+z")) << sample.file;
  }
  EXPECT_TRUE(detect(cad.filePath(QStringLiteral("no such file.step"))).software.isEmpty());
}

TEST(CadOrientationTest, QuarterTurnsAreRightHandedAboutTheirAxis) {
  // 90° about z takes x to y; about x, y to z; about y, z to x
  auto p = apply(quarterTurn(QStringLiteral("z"), 90), 1, 0, 0);
  EXPECT_EQ(p, (std::array<double, 3>{0, 1, 0}));
  p = apply(quarterTurn(QStringLiteral("x"), 90), 0, 1, 0);
  EXPECT_EQ(p, (std::array<double, 3>{0, 0, 1}));
  p = apply(quarterTurn(QStringLiteral("Y"), 90), 0, 0, 1);
  EXPECT_EQ(p, (std::array<double, 3>{1, 0, 0}));
  p = apply(quarterTurn(QStringLiteral("z"), -90), 1, 0, 0);
  EXPECT_EQ(p, (std::array<double, 3>{0, -1, 0}));
  p = apply(quarterTurn(QStringLiteral("z"), 180), 1, 2, 3);
  EXPECT_EQ(p, (std::array<double, 3>{-1, -2, 3}));
  EXPECT_TRUE(isIdentity(compose(quarterTurn(QStringLiteral("x"), 90), quarterTurn(QStringLiteral("x"), 270))));
  EXPECT_TRUE(isIdentity(quarterTurn(QStringLiteral("x"), 45)));
  EXPECT_TRUE(isIdentity(quarterTurn(QStringLiteral("w"), 90)));
  EXPECT_TRUE(isIdentity(quarterTurn(QStringLiteral("z"), 360)));
  // 90° about x is what makes a y-up part's y up
  EXPECT_EQ(quarterTurn(QStringLiteral("x"), 90), turnToZ(QStringLiteral("+y")));
}

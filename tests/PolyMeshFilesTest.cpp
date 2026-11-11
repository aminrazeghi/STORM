#include <gtest/gtest.h>

#include "cfdengine/PolyMeshFiles.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

namespace {

QByteArray header(const char *format, int labelBits, const char *note) {
  return QByteArray("/*--------------------------------*- C++ -*----------------------------------*\\\n"
                    "\\*---------------------------------------------------------------------------*/\n"
                    "FoamFile\n{\n    version     2.0;\n    format      ") +
         format + ";\n    arch        \"LSB;label=" + QByteArray::number(labelBits) +
         ";scalar=64\";\n    class       labelList;\n" + note +
         "    location    \"constant/polyMesh\";\n    object      owner;\n}\n"
         "// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //\n\n\n";
}

void write(const QString &path, const QByteArray &contents) {
  QDir().mkpath(QFileInfo(path).path());
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(contents);
}

template <typename Label> QByteArray binaryList(const std::vector<Label> &labels) {
  QByteArray list = QByteArray::number(qint64(labels.size())) + "\n(";
  list.append(reinterpret_cast<const char *>(labels.data()), qsizetype(labels.size() * sizeof(Label)));
  return list + ")\n";
}

} // namespace

TEST(PolyMeshFilesTest, TheNoteInOwnersHeaderGivesTheCells) {
  QTemporaryDir dir;
  write(dir.filePath("owner"), header("ascii", 32, "    note        \"nPoints:8  nCells:1234  nFaces:6\";\n") + "3\n(\n0\n0\n0\n)\n");
  EXPECT_EQ(PolyMeshFiles::cells(dir.path()), 1234);
}

// cfMesh writes no note
TEST(PolyMeshFilesTest, WithoutANoteTheHighestOwnerCounts) {
  QTemporaryDir dir;
  // A number split across the 4 MB pieces is still one number
  QByteArray list = "7\n(\n0\n0\n1\n12\n2\n5\n3\n)\n";
  write(dir.filePath("owner"), header("ascii", 32, "") + list);
  EXPECT_EQ(PolyMeshFiles::cells(dir.path()), 13);

  QByteArray many = "300000\n(\n";
  for (int i = 0; i < 300000; ++i)
    many += QByteArray::number(i % 1000 == 999 ? 99999 : i / 7) + '\n';
  write(dir.filePath("owner"), header("ascii", 32, "") + many + ")\n");
  EXPECT_EQ(PolyMeshFiles::cells(dir.path()), 100000);
}

TEST(PolyMeshFilesTest, BinaryOwnersOfEitherLabelSize) {
  QTemporaryDir dir;
  write(dir.filePath("owner"), header("binary", 32, "") + binaryList<qint32>({0, 0, 4, 41, 2}));
  EXPECT_EQ(PolyMeshFiles::cells(dir.path()), 42);
  // A label of 10 as bytes is '\n', and 40 is '(': the list is binary, not text
  write(dir.filePath("owner"), header("binary", 64, "") + binaryList<qint64>({10, 40, 5000000000LL, 3}));
  EXPECT_EQ(PolyMeshFiles::cells(dir.path()), 5000000001LL);
}

TEST(PolyMeshFilesTest, NoOwnerIsNoCells) {
  QTemporaryDir dir;
  EXPECT_EQ(PolyMeshFiles::cells(dir.path()), 0);
  write(dir.filePath("owner"), "not a mesh");
  EXPECT_EQ(PolyMeshFiles::cells(dir.path()), 0);
}

TEST(PolyMeshFilesTest, ADecomposedCaseAddsItsProcessors) {
  QTemporaryDir dir;
  for (int processor = 0; processor < 2; ++processor) {
    const QString mesh = dir.filePath(QStringLiteral("processor%1/constant/polyMesh").arg(processor));
    write(mesh + "/boundary", "0()");
    write(mesh + "/owner", header("ascii", 32, "    note        \"nCells:10\";\n") + "1(0)");
    write(mesh + "/faces", QByteArray(100, 'x'));
  }
  EXPECT_EQ(PolyMeshFiles::meshDirectories(dir.path()).size(), 2);
  EXPECT_EQ(PolyMeshFiles::caseCells(dir.path()), 20);
  EXPECT_GT(PolyMeshFiles::caseMeshBytes(dir.path()), 200);

  // A serial mesh is the mesh, whatever processor* holds
  write(dir.filePath("constant/polyMesh/boundary"), "0()");
  write(dir.filePath("constant/polyMesh/owner"), header("ascii", 32, "    note        \"nCells:7\";\n") + "1(0)");
  write(dir.filePath("constant/polyMesh/points.gz"), QByteArray(50, 'x'));
  EXPECT_EQ(PolyMeshFiles::caseCells(dir.path()), 7);
  const qint64 bytes = PolyMeshFiles::caseMeshBytes(dir.path());
  EXPECT_GE(bytes, 53);
  EXPECT_LT(bytes, 1000);
}

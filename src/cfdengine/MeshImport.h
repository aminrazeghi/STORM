#ifndef MESHIMPORT_H
#define MESHIMPORT_H

#include <QList>
#include <QVariant>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

class IForkAdapter;

/**
 * The mesh formats OpenFOAM's converters (applications/utilities/mesh/conversion)
 * turn into a case's mesh, and how each is run. What is the same in both forks is
 * here; which program converts a format, if any, is the fork adapter's
 * (IForkAdapter::meshConverter).
 */
namespace MeshImport {

// One switch or value of a converter, offered as it is in the program's -help
struct Option {
  QString key;        // "2D", the name a request uses
  QString flag;       // "-2D"
  QString type;       // "bool" (the flag alone), "number" or "choice" (the flag and a value)
  QString label;      // what the panel shows
  QString hint;
  QVariant defaultValue;
  // A number equal to this, such as no thickness, writes no flag at all
  double off = 0;
  QStringList choices;
  // The forks whose converter has it ("esi", "foundation"); empty is both
  QStringList forks;
};

struct Format {
  enum class Input {
    File,       // the file is the converter's argument
    Prefix,     // a set of files of one name: the argument is that name without extension
    FileOption, // the file goes with -file (kivaToFoam, which otherwise reads otape17)
    CaseFile    // the file is copied to caseFile in the case, which the program reads (blockMesh)
  };

  QString id;
  QString label;        // "Gmsh"
  QString summary;      // one sentence, for people
  Input input = Input::File;
  // What the file dialog offers; for a Prefix, the files of the set it reads
  QStringList extensions;
  // For a Prefix: the files that must be there, by extension, and those read if there
  QStringList required;
  QStringList optional;
  // Whether the converter takes -scale, in which forks (empty: both), and its own default
  bool scales = false;
  QStringList scaleForks;
  double defaultScale = 1;
  QList<Option> options;
  // For a CaseFile: where in the case the file goes ("system/blockMeshDict")
  QString caseFile;
};

// Every format, in the order the panel lists them
const QList<Format> &formats();
const Format *format(const QString &id);

// The files a format reads for the file chosen, the chosen one first: one file, or each of
// a Prefix's set that exists, as it is or gzipped (mesh.vrt.gz), which OpenFOAM reads too
QStringList inputFiles(const Format &format, const QString &file);
// Why the file chosen cannot be converted, such as a Prefix's missing .cel; empty if it can
QString inputProblem(const Format &format, const QString &file);
// A Prefix's name: the file without the set's extension ("mesh" for "mesh.vrt" or "mesh.vrt.gz")
QString prefixOf(const Format &format, const QString &file);

// Whether this fork's converter takes -scale, and the options it has
bool scales(const Format &format, const QString &forkKey);
QList<Option> options(const Format &format, const QString &forkKey);

/**
 * The converter's arguments: its options from values by key (any not given keeps the
 * option's default), -scale where it differs from the converter's default, and the
 * input, as the file, a Prefix's name, or -file <file>. input is what the converter
 * reads, which may be a copy in the case.
 */
QStringList arguments(const Format &format, const QString &forkKey, const QString &input, double scale,
                      const QVariantMap &values);

// The format, its converter in this fork, and whether it can be used here, for the panel:
// id, label, summary, input ("file", "prefix", "fileOption", "caseFile"), extensions, required,
// optional, scales, defaultScale, options, program, available, and reason when not.
// installed tells whether the installation has a program; null when it is not known
QVariantMap describe(const Format &format, const IForkAdapter &adapter,
                     const std::function<bool(const QString &)> &installed);

} // namespace MeshImport

#endif // MESHIMPORT_H

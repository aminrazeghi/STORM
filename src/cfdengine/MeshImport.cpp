#include "MeshImport.h"

#include "solvers/ForkAdapter.h"

#include <QCoreApplication>
#include <QFileInfo>

#include <cmath>

namespace MeshImport {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("MeshImport", text); }

Option boolOption(const QString &key, const QString &label, const QString &hint, bool value = false,
                  const QStringList &forks = {}) {
  Option option;
  option.key = key;
  option.flag = QLatin1Char('-') + key;
  option.type = QStringLiteral("bool");
  option.label = label;
  option.hint = hint;
  option.defaultValue = value;
  option.forks = forks;
  return option;
}

// 2-D meshes of fluentMeshToFoam and plot3dToFoam: extruded by a thickness, none is 3-D
Option thickness() {
  Option option;
  option.key = QStringLiteral("2D");
  option.flag = QStringLiteral("-2D");
  option.type = QStringLiteral("number");
  option.label = tr("2-D thickness");
  option.hint = tr("For a 2-D mesh: the thickness it is extruded to, one cell, before scaling. 0 for a 3-D mesh.");
  option.defaultValue = 0.0;
  option.off = 0;
  return option;
}

const QStringList kStarFiles = {QStringLiteral("vrt"), QStringLiteral("cel"), QStringLiteral("bnd")};

QList<Format> makeFormats() {
  QList<Format> list;
  const auto add = [&list](Format format) { list.append(std::move(format)); };
  using Input = Format::Input;
  const QStringList esi{QStringLiteral("esi")};

  // A blockMesh dictionary, made elsewhere or by hand: copied into the case, where
  // blockMesh reads it, so the case meshes itself again as any blockMesh case does
  {
    Format f;
    f.id = QStringLiteral("blockMesh");
    f.label = QStringLiteral("blockMeshDict");
    f.summary = tr("A blockMesh dictionary: copied into the case as system/blockMeshDict and meshed by blockMesh. "
                   "Its blocks, grading, and patches are the dictionary's, and so is its scale "
                   "(scale or convertToMeters).");
    f.input = Input::CaseFile;
    f.caseFile = QStringLiteral("system/blockMeshDict");
    add(f);
  }
  // Arguments and options as each program's -help gives them in v2606 and 12, and
  // each converted with them (MeshImportInstallTest), but cfx4 and ccm, for want of a file
  {
    Format f;
    f.id = QStringLiteral("ansys");
    f.label = QStringLiteral("ANSYS");
    f.summary = tr("An ANSYS mesh written as text (.ans), as from ANSYS's CDWRITE.");
    f.extensions = {QStringLiteral("ans")};
    f.scales = true;
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("ccm");
    f.label = QStringLiteral("STAR-CCM+ (CCM)");
    f.summary = tr("A STAR-CCM+ mesh exported as .ccm. Its converter is built only where OpenFOAM was "
                   "compiled with the libccmio library, which most installations are not.");
    f.extensions = {QStringLiteral("ccm"), QStringLiteral("ccmg")};
    f.scales = true;
    f.scaleForks = esi;
    f.options = {boolOption(QStringLiteral("solids"), tr("Keep solid cells"),
                            tr("Treats solid cells like fluid ones instead of removing them."), false, esi),
                 boolOption(QStringLiteral("noBaffles"), tr("Merge baffles"),
                            tr("Removes baffles by merging their faces."), false, esi)};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("cfx4");
    f.label = QStringLiteral("CFX-4");
    f.summary = tr("A CFX-4 geometry file (.geo) of hexahedral blocks.");
    f.extensions = {QStringLiteral("geo")};
    f.scales = true;
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("ensight");
    f.label = QStringLiteral("EnSight Gold");
    f.summary = tr("The geometry of an EnSight Gold case: its .geo file, or the geometry file a .case names.");
    f.extensions = {QStringLiteral("geo"), QStringLiteral("geom")};
    f.scales = true;
    f.options = {boolOption(QStringLiteral("keepHandedness"), tr("Keep inverted cells"),
                            tr("Leaves cells as the file has them instead of flipping inverted ones.")) };
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("fire");
    f.label = QStringLiteral("AVL FIRE");
    f.summary = tr("An AVL FIRE polyhedral mesh: .fpma (text) or .fpmb (binary), or compressed as .fpmaz, .fpmbz.");
    f.extensions = {QStringLiteral("fpma"), QStringLiteral("fpmb"), QStringLiteral("fpmaz"), QStringLiteral("fpmbz")};
    f.scales = true;
    f.options = {boolOption(QStringLiteral("check"), tr("Check edges"), tr("Checks the mesh's edges as well."))};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("fluent3D");
    f.label = QStringLiteral("Fluent 3-D");
    f.summary = tr("A Fluent mesh with polyhedral cells, written as text (.msh, or the mesh of a .cas).");
    f.extensions = {QStringLiteral("msh"), QStringLiteral("cas")};
    f.scales = true;
    f.options = {boolOption(QStringLiteral("cubit"), tr("Written by Cubit"),
                            tr("Reads the irregularities of Fluent files written by Cubit."))};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("fluent");
    f.label = QStringLiteral("Fluent");
    f.summary = tr("A Fluent mesh of standard cells written as text (.msh), 2-D or 3-D.");
    f.extensions = {QStringLiteral("msh")};
    f.scales = true;
    Option zones = boolOption(QStringLiteral("writeZones"), tr("Keep cell zones"),
                              tr("Writes the file's cell zones as zones of the mesh."));
    f.options = {thickness(), zones};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("gambit");
    f.label = QStringLiteral("GAMBIT");
    f.summary = tr("A GAMBIT neutral file (.neu).");
    f.extensions = {QStringLiteral("neu")};
    f.scales = true;
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("gmsh");
    f.label = QStringLiteral("Gmsh");
    f.summary = tr("A Gmsh mesh (.msh) as text, its boundary named by physical groups. OpenCFD's releases read "
                   "format 4.1 and 2.2; the Foundation's read 2.2 only.");
    f.extensions = {QStringLiteral("msh")};
    f.options = {boolOption(QStringLiteral("keepOrientation"), tr("Keep orientation"),
                            tr("Keeps prisms and hexahedra as the file orders their points."))};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("ideasUnv");
    f.label = QStringLiteral("I-DEAS universal");
    f.summary = tr("An I-DEAS universal file (.unv), as Salome, Gmsh, and others write.");
    f.extensions = {QStringLiteral("unv")};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("kiva");
    f.label = QStringLiteral("KIVA");
    f.summary = tr("A KIVA-3 or KIVA-3V grid file, otape17 by default.");
    f.input = Input::FileOption;
    f.extensions = {};
    Option version;
    version.key = QStringLiteral("version");
    version.flag = QStringLiteral("-version");
    version.type = QStringLiteral("choice");
    version.label = tr("KIVA version");
    version.hint = tr("Which KIVA wrote the file.");
    version.choices = {QStringLiteral("kiva3v"), QStringLiteral("kiva3")};
    version.defaultValue = QStringLiteral("kiva3v");
    f.options = {version};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("adventure");
    f.label = QStringLiteral("ADVENTURE");
    f.summary = tr("An ADVENTURE .msh file of tetrahedra, or of hexahedra. It names no boundary, so the "
                   "boundary is one patch.");
    f.extensions = {QStringLiteral("msh")};
    f.options = {boolOption(QStringLiteral("hex"), tr("Hexahedra"), tr("The file holds hexahedra instead of tetrahedra."))};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("netgen");
    f.label = QStringLiteral("Netgen neutral");
    f.summary = tr("A Netgen mesh exported in its neutral format, of tetrahedra.");
    f.extensions = {QStringLiteral("neutral"), QStringLiteral("neu"), QStringLiteral("mesh")};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("plot3d");
    f.label = QStringLiteral("PLOT3D");
    f.summary = tr("A structured PLOT3D grid as text, of one or several blocks.");
    f.extensions = {QStringLiteral("xyz"), QStringLiteral("p3d"), QStringLiteral("x"), QStringLiteral("grd")};
    f.scales = true;
    f.options = {thickness(),
                 boolOption(QStringLiteral("singleBlock"), tr("One block"),
                            tr("The file has one block, without a count of blocks first.")),
                 boolOption(QStringLiteral("noBlank"), tr("No IBLANK values"),
                            tr("The file has only the coordinates. Untick it for a file with IBLANK values after them."), true)};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("samm");
    f.label = QStringLiteral("STAR-CD SAMM");
    f.summary = tr("A STAR-CD mesh with SAMM cells: choose its .vrt, .cel, or .bnd file; all three are read.");
    f.input = Input::Prefix;
    f.extensions = kStarFiles;
    f.required = {QStringLiteral("vrt"), QStringLiteral("cel")};
    f.optional = {QStringLiteral("bnd")};
    f.scales = true;
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("star3");
    f.label = QStringLiteral("STAR-CD v3");
    f.summary = tr("A pro-STAR v3 mesh: choose its .vrt, .cel, or .bnd file; all three are read.");
    f.input = Input::Prefix;
    f.extensions = kStarFiles;
    f.required = {QStringLiteral("vrt"), QStringLiteral("cel")};
    f.optional = {QStringLiteral("bnd")};
    f.scales = true;
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("star4");
    f.label = QStringLiteral("STAR-CD v4");
    f.summary = tr("A pro-STAR v4 mesh: choose its .vrt, .cel, or .bnd file; all three are read. Its coordinates "
                   "are taken as millimetres unless the scale says otherwise.");
    f.input = Input::Prefix;
    f.extensions = kStarFiles;
    f.required = {QStringLiteral("vrt"), QStringLiteral("cel")};
    f.optional = {QStringLiteral("bnd"), QStringLiteral("inp")};
    f.scales = true;
    f.defaultScale = 0.001;
    f.options = {boolOption(QStringLiteral("solids"), tr("Keep solid cells"),
                            tr("Treats solid cells like fluid ones instead of removing them."))};
    add(f);
  }
  {
    Format f;
    f.id = QStringLiteral("tetgen");
    f.label = QStringLiteral("TetGen");
    f.summary = tr("A TetGen mesh: choose its .node, .ele, or .face file. The .face file names the boundary; "
                   "without it the boundary is one patch.");
    f.input = Input::Prefix;
    f.extensions = {QStringLiteral("node"), QStringLiteral("ele"), QStringLiteral("face")};
    f.required = {QStringLiteral("node"), QStringLiteral("ele")};
    f.optional = {QStringLiteral("face")};
    f.options = {boolOption(QStringLiteral("noFaceFile"), tr("Ignore the .face file"),
                            tr("Makes the boundary one patch even where a .face file is there."))};
    add(f);
  }
  return list;
}

bool inFork(const QStringList &forks, const QString &forkKey) { return forks.isEmpty() || forks.contains(forkKey); }

QString number(double value) { return QString::number(value, 'g', 17); }

} // namespace

const QList<Format> &formats() {
  static const QList<Format> list = makeFormats();
  return list;
}

const Format *format(const QString &id) {
  for (const Format &entry : formats()) {
    if (entry.id == id)
      return &entry;
  }
  return nullptr;
}

QString prefixOf(const Format &format, const QString &file) {
  // OpenFOAM reads <name>.gz where <name> is not there, as the tutorials' STAR-CD files are
  QString path = QFileInfo(file).filePath();
  if (path.endsWith(QLatin1String(".gz"), Qt::CaseInsensitive))
    path.chop(3);
  const QString suffix = QFileInfo(path).suffix();
  if (format.extensions.contains(suffix, Qt::CaseInsensitive))
    path.chop(suffix.size() + 1);
  return path;
}

namespace {

// A file of a Prefix's set, as it is or gzipped; empty if neither is there
QString setMember(const QString &prefix, const QString &extension) {
  const QString path = prefix + QLatin1Char('.') + extension;
  for (const QString &candidate : {path, path + QStringLiteral(".gz")}) {
    if (QFileInfo(candidate).isFile())
      return candidate;
  }
  return {};
}

} // namespace

QStringList inputFiles(const Format &format, const QString &file) {
  if (format.input != Format::Input::Prefix)
    return {file};
  QStringList files{file};
  const QString prefix = prefixOf(format, file);
  for (const QString &extension : format.required + format.optional) {
    const QString path = setMember(prefix, extension);
    if (!path.isEmpty() && !files.contains(path))
      files << path;
  }
  return files;
}

QString inputProblem(const Format &format, const QString &file) {
  if (!QFileInfo(file).isFile())
    return tr("Cannot read the mesh file: %1").arg(file);
  if (format.input != Format::Input::Prefix)
    return {};
  const QString prefix = prefixOf(format, file);
  QStringList missing;
  for (const QString &extension : format.required) {
    if (setMember(prefix, extension).isEmpty())
      missing << QFileInfo(prefix).fileName() + QLatin1Char('.') + extension;
  }
  if (missing.isEmpty())
    return {};
  return tr("A %1 mesh needs %2 beside the file chosen.").arg(format.label, missing.join(tr(" and ")));
}

bool scales(const Format &format, const QString &forkKey) { return format.scales && inFork(format.scaleForks, forkKey); }

QList<Option> options(const Format &format, const QString &forkKey) {
  QList<Option> list;
  for (const Option &option : format.options) {
    if (inFork(option.forks, forkKey))
      list << option;
  }
  return list;
}

QStringList arguments(const Format &format, const QString &forkKey, const QString &input, double scale,
                      const QVariantMap &values) {
  QStringList list;
  for (const Option &option : options(format, forkKey)) {
    const QVariant value = values.contains(option.key) ? values.value(option.key) : option.defaultValue;
    if (option.type == QLatin1String("bool")) {
      if (value.toBool())
        list << option.flag;
    } else if (option.type == QLatin1String("number")) {
      bool ok = false;
      const double number = value.toDouble(&ok);
      if (ok && std::isfinite(number) && number != option.off)
        list << option.flag << MeshImport::number(number);
    } else if (option.type == QLatin1String("choice")) {
      const QString choice = value.toString();
      if (option.choices.contains(choice) && choice != option.defaultValue.toString())
        list << option.flag << choice;
    }
  }
  if (scales(format, forkKey) && std::isfinite(scale) && scale > 0 && scale != format.defaultScale)
    list << QStringLiteral("-scale") << number(scale);
  switch (format.input) {
  case Format::Input::File:
    list << input;
    break;
  case Format::Input::Prefix:
    list << prefixOf(format, input);
    break;
  case Format::Input::FileOption:
    list << QStringLiteral("-file") << input;
    break;
  case Format::Input::CaseFile:
    break;
  }
  return list;
}

QVariantMap describe(const Format &format, const IForkAdapter &adapter,
                     const std::function<bool(const QString &)> &installed) {
  const QString fork = adapter.forkKey();
  const QString program = adapter.meshConverter(format.id);
  QString reason;
  if (program.isEmpty())
    reason = adapter.missingConverterReason(format.id);
  else if (installed && !installed(program))
    reason = format.id == QLatin1String("ccm")
                 ? tr("This OpenFOAM was built without %1, which needs the libccmio library.").arg(program)
                 : tr("This OpenFOAM installation has no %1.").arg(program);

  QVariantList optionList;
  for (const Option &option : options(format, fork)) {
    optionList << QVariantMap{{QStringLiteral("key"), option.key},
                              {QStringLiteral("type"), option.type},
                              {QStringLiteral("label"), option.label},
                              {QStringLiteral("hint"), option.hint},
                              {QStringLiteral("defaultValue"), option.defaultValue},
                              {QStringLiteral("choices"), option.choices}};
  }
  static const char *const kInputs[] = {"file", "prefix", "fileOption", "caseFile"};
  return {{QStringLiteral("id"), format.id},
          {QStringLiteral("label"), format.label},
          {QStringLiteral("summary"), format.summary},
          {QStringLiteral("input"), QString::fromLatin1(kInputs[int(format.input)])},
          {QStringLiteral("extensions"), format.extensions},
          {QStringLiteral("required"), format.required},
          {QStringLiteral("optional"), format.optional},
          {QStringLiteral("scales"), scales(format, fork)},
          {QStringLiteral("defaultScale"), format.defaultScale},
          {QStringLiteral("options"), optionList},
          {QStringLiteral("caseFile"), format.caseFile},
          {QStringLiteral("program"), program},
          {QStringLiteral("available"), reason.isEmpty()},
          {QStringLiteral("reason"), reason}};
}

} // namespace MeshImport

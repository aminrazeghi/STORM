#ifndef ICASELAYOUT_H
#define ICASELAYOUT_H

#include <QString>

#include <memory>

/**
 * ICaseLayout — where a case's files go. Every file a solver, module, or addon writes
 * is named logically, such as "constant/g" (after the fork adapter's names), and
 * placed by pathFor with the region it belongs to: one region's case keeps OpenFOAM's
 * usual paths, while a multi-region case puts each region's files in a directory of
 * its name, as "constant/heater/thermophysicalProperties" and "0/fluid/T". Files of
 * the case as a whole, such as system/controlDict, are asked for with no region.
 *
 * No writer builds a case path itself: CaseLayoutTest checks the sources for it.
 */
class ICaseLayout {
public:
  virtual ~ICaseLayout() = default;

  // "singleRegion" or "multiRegion", as a blueprint's layout; anything else is single
  static std::unique_ptr<ICaseLayout> create(const QString &kind);

  virtual QString pathFor(const QString &file, const QString &region = {}) const = 0;
  virtual bool multiRegion() const = 0;
};

/**
 * The logical names of the files writers use, which pathFor places. Fork-dependent
 * names (transportProperties, momentumTransport, ...) come from IForkAdapter::name.
 */
namespace CaseFile {
QString controlDict();
QString fvSchemes();
QString fvSolution();
QString decomposeParDict();
// The mesh's patches, which a run sets the types of (StepPipeline's patches stage)
QString boundary();
QString setFieldsDict();
QString topoSetDict();
QString g();
// A mesh that changes as it runs (refinement at the free surface)
QString dynamicMeshDict();
// The project's parameters, which other files #include (ParameterReferences)
QString caseParameters();
// A surface of the project as OpenFOAM's tools read it
QString triSurface(const QString &name);
// The copy of a project's STL a selector reads (surfaceToCell), apart from meshing's
// copies in constant/triSurface, which meshing renames and replaces
QString selectorSurface(const QString &name);
// The file of a field in the time directory 0
QString field(const QString &name);
// Where a case whose run rewrites its starting fields (setFields, potentialFoam) keeps
// the fields as STORM wrote them: "0.orig/U" for "0/U" (after the layout, so
// "0.orig/fluid/T" too), and each run starts by copying 0.orig to 0. Anything outside 0
// is returned as it is.
QString originalField(const QString &path);
// The other way: "0/U" for "0.orig/U"; anything outside 0.orig as it is
QString workingField(const QString &path);
// The directories themselves
QString initialTime();
QString originalInitialTime();
// "constant", "system", or "0": the directory a logical file is in, which is its
// FoamFile header's location
QString location(const QString &file);
} // namespace CaseFile

#endif // !ICASELAYOUT_H

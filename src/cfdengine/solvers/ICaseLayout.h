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
// A surface of the project as OpenFOAM's tools read it
QString triSurface(const QString &name);
// The file of a field in the time directory 0
QString field(const QString &name);
// "constant", "system", or "0": the directory a logical file is in, which is its
// FoamFile header's location
QString location(const QString &file);
} // namespace CaseFile

#endif // !ICASELAYOUT_H

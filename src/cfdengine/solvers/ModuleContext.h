#ifndef MODULECONTEXT_H
#define MODULECONTEXT_H

#include "DictBuilder.h"
#include "EffectiveCase.h"

class ICaseLayout;
class IForkAdapter;

/**
 * ModuleContext — what a physics module writes into: one region of the effective
 * case, the files being generated, where they go (the layout), and the fork's names.
 * Every path is logical ("constant/g", or a fork name) and placed by the layout.
 */
struct ModuleContext {
  const EffectiveCase &effective;
  const EffectiveRegion &region;
  const ICaseLayout &layout;
  const IForkAdapter &adapter;
  DictBuilder &builder;
  // Whether time advances in this case (Euler) or not (steadyState)
  bool steady = true;

  // A file of this region, created with this class if missing
  DictFile &file(const QString &logical, const QString &foamClass = QStringLiteral("dictionary")) const;
  // A file of the case as a whole, such as controlDict
  DictFile &caseFile(const QString &logical) const;
  DictNode &schemes() const;
  DictNode &solution() const;
  // fvSolution's solver entry for this key, such as p or "(k|epsilon)"
  DictNode &linearSolver(const QString &key) const;
  // A convection scheme, bounded in a steady case as OpenFOAM's tutorials have it
  QString convectionScheme(const QString &scheme) const;
};

#endif // !MODULECONTEXT_H

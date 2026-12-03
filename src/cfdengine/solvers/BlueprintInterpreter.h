#ifndef BLUEPRINTINTERPRETER_H
#define BLUEPRINTINTERPRETER_H

#include "EffectiveCase.h"
#include "scope/CaseSetup.h"

#include <QJsonObject>
#include <QStringList>

class Catalog;
class IForkAdapter;
struct SolverDefinition;

/**
 * BlueprintInterpreter — applies a solver's blueprint and the catalogs to a CaseSetup,
 * giving the EffectiveCase: the case as that solver would write it, and what is wrong
 * with it. Values the solver has no place for stay in the setup, dormant. It holds no
 * case state: the same interpreter serves every case.
 */
class BlueprintInterpreter {
public:
  // adapter, if any, confirms the solver's ◐ tags; none count without one
  explicit BlueprintInterpreter(const Catalog &catalog, const IForkAdapter *adapter = nullptr);

  EffectiveCase interpret(const SolverDefinition &solver, const CaseSetup &setup) const;

  // Sets a patch's role and the condition of each field the region has from a preset of
  // bcPresets.json, with these inputs (the preset's defaults for any left out). Fields
  // the region lacks are skipped; ones it gains later take their role's default.
  QList<Issue> applyPreset(const SolverDefinition &solver, CaseSetup &setup, const QString &region, const QString &patch,
                           const QString &preset, const QJsonObject &inputs = {}) const;
  // A preset's inputs' defaults for a region: its own, or its inputDefaults where the
  // region has that field (an absolute pressure where p_rgh is absolute)
  // Whether a preset can be applied to a patch of the region: its region type, and each
  // field it needs present and taking one of its conditions (a heat flux only where T
  // takes one)
  bool presetFits(const QString &preset, const EffectiveRegion *region) const;
  QJsonObject presetInputDefaults(const QString &preset, const EffectiveRegion *region) const;

  // The patch roles a user can give, and those that are a constraint type
  static QStringList roles();
  static QStringList constraintRoles();

  // Why an addon of addons.json cannot be used in a region (its modules, the solver's
  // tags, the region's facets, and what the fork adapter supports), or empty if it can.
  // Without an adapter, an addon that needs a feature is not available.
  static QString addonUnavailableReason(const Catalog &catalog, const QJsonObject &addon, const SolverDefinition &solver,
                                        const EffectiveRegion &region, const IForkAdapter *adapter);

private:
  const Catalog &m_catalog;
  const IForkAdapter *m_adapter;
};

#endif // !BLUEPRINTINTERPRETER_H

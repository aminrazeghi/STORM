#ifndef IPHYSICSMODULE_H
#define IPHYSICSMODULE_H

#include "../CaseModel.h"
#include "Command.h"
#include "DictBuilder.h"
#include "Issue.h"
#include "Region.h"

#include <QMap>
#include <QStringList>
#include <QVector>

class IForkAdapter;

// A field in 0/
struct FieldSpec {
  QString name;
  // volScalarField or volVectorField
  QString foamClass;
  QString dimensions;

  bool operator==(const FieldSpec &other) const { return name == other.name; }
};

/**
 * IPhysicsModule — one piece of physics a solver composes, such as turbulence or
 * gravity. A module holds no case state: everything comes from the CaseModel and
 * Region it is given. It contributes entries to shared files and never owns a whole
 * one, apart from its own fields and properties.
 */
class IPhysicsModule {
public:
  virtual ~IPhysicsModule() = default;

  // As in solvers.json: "turbulence"
  virtual QString id() const = 0;
  // The fields this module needs in 0/, for this region's settings
  virtual QVector<FieldSpec> fields(const Region &region) const = 0;
  // Fields of other modules this one makes unnecessary: VoF solves p_rgh, not p
  virtual QStringList replacedFields(const Region &) const { return {}; }
  // The Physics panel's sections this module adds
  virtual QStringList uiSections() const = 0;
  // The boundary conditions a field of this module can take; empty for other fields
  virtual QStringList bcTypes(const QString &field) const = 0;
  // Facet → tag of what the region's settings choose, such as {"turbulence": "rans"},
  // which the solver checks against its tags
  virtual QMap<QString, QString> facetTags(const Region &) const { return {}; }
  virtual QList<Issue> validate(const CaseModel &model) const = 0;
  // Adds this module's entries for one region. An error means the files are not usable.
  virtual QList<Issue> contribute(const CaseModel &model, const Region &region, DictBuilder &builder,
                                  const IForkAdapter &adapter) const = 0;
  // What must run before the solver, such as setFields
  virtual QList<Command> preSteps(const Region &) const { return {}; }
};

#endif // !IPHYSICSMODULE_H

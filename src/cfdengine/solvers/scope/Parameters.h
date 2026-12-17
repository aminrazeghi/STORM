#ifndef PARAMETERS_H
#define PARAMETERS_H

#include "../Issue.h"
#include "CaseSetup.h"
#include "Expression.h"
#include "Unit.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

/**
 * Parameters — the project's parameters worked out, and the settings that use them.
 *
 * A parameter's expression may use other parameters, in any order they are listed;
 * a parameter that uses itself, through others or not, has no value. Settings given
 * by an expression (ValueStore's expressions) hold the number it gives, which resolve()
 * works out again whenever a parameter or an expression changes.
 */
namespace Parameters {

struct Evaluated {
  std::optional<double> value;
  // Why there is no value
  QString error;
  // What the expression's units come to, unknown if a parameter's unit is
  Unit unit;
  // Adding values of different units, or a function of a value with units
  QString unitWarning;
};

class Table {
public:
  explicit Table(const QVector<Parameter> &parameters);

  bool contains(const QString &name) const { return m_index.contains(name); }
  std::optional<double> value(const QString &name) const;
  QString error(const QString &name) const;
  // The unit given, or else what its expression's units come to
  Unit unit(const QString &name) const;
  // Its expression's units against the unit given, if they differ
  QString unitWarning(const QString &name) const;
  // Those that can be worked out, each after those it uses
  QStringList order() const { return m_order; }

  Evaluated evaluate(const QString &text) const;

private:
  void work(int index, QStringList &path);

  QVector<Parameter> m_parameters;
  QHash<QString, int> m_index;
  QVector<Evaluated> m_results;
  QVector<int> m_state;
  QStringList m_order;
};

// Whose number an expression's key is: a setting of the store's by its scope path; a user
// material's property, "materials/<name>#<property>"; or a meshing setting,
// "mesh/<blockMesh|snappyHexMesh|cfMesh>#<pointer>", which is the project's, not the
// setup's: MeshParameters keeps those.
inline const QString kMaterialPrefix = QStringLiteral("materials/");
inline const QString kMeshPrefix = QStringLiteral("mesh/");
inline bool isMaterialKey(const QString &key) { return key.startsWith(kMaterialPrefix); }
inline bool isMeshKey(const QString &key) { return key.startsWith(kMeshPrefix); }
QString materialKey(const QString &material, const QString &property);
// The number a key is of, Undefined for a meshing one or none; and setting it
QJsonValue number(const CaseSetup &setup, const QString &key);
void setNumber(CaseSetup &setup, const QString &key, double value);
// An expression for a setting that is a whole number: in round(), unless it rounds already
QString wholeExpression(const QString &text);

// The expressions' numbers worked out again into the setup: one that cannot be worked
// out keeps its number, and its error is among problems(). Meshing's are left alone.
void resolve(CaseSetup &setup);
// What is wrong: names, unknown or used in a loop, and expressions without a value.
// Errors, as a case written with them would hold numbers that no longer follow.
QList<Issue> problems(const CaseSetup &setup);
// Where a value given by an expression has units other than the setting's: warnings,
// for each key, or its path, whose expected unit is known
QList<Issue> unitWarnings(const CaseSetup &setup, const QHash<QString, QString> &expectedUnits);

// The keys of the settings that use a parameter, and the parameters that do, as
// "parameter:<name>"
QStringList usersOf(const CaseSetup &setup, const QString &name);
// Renames a parameter and every use of it; false with error set for a name that cannot be
bool rename(CaseSetup &setup, const QString &from, const QString &to, QString *error = nullptr);
// Why a parameter cannot have this name, or empty
QString nameProblem(const CaseSetup &setup, const QString &name, const QString &except = {});

// A setting's key in words: "inlet › U › value (y)"
QString label(const QString &key);

} // namespace Parameters

#endif // !PARAMETERS_H

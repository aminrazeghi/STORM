#include "Parameters.h"

#include "ScopePath.h"

#include <QObject>

namespace Parameters {

namespace {

enum State { Unvisited = 0, Working = 1, Done = 2 };

// Entries at the top of the case's files, where the included parameters go too: one of
// these names would take the place of the file's own
const QStringList &reservedNames() {
  static const QStringList names = {
      "FoamFile", "dimensions", "internalField", "boundaryField", "application", "solver",
      "startFrom", "startTime", "stopAt", "endTime", "deltaT", "writeControl", "writeInterval", "purgeWrite",
      "writeFormat", "writePrecision", "writeCompression", "timeFormat", "timePrecision", "runTimeModifiable",
      "adjustTimeStep", "maxCo", "maxAlphaCo", "maxDeltaT", "maxDi", "functions", "libs", "regionSolvers",
      "numberOfSubdomains", "method", "coeffs", "default", "include", "regions",
      "simulationType", "RAS", "LES", "laminar", "transportModel", "thermoType", "mixture", "solvers", "SIMPLE",
      "PISO", "PIMPLE", "relaxationFactors", "potentialFlow", "defaultFieldValues", "actions",
      // Meshing's dictionaries
      "scale", "convertToMeters", "prescale", "vertices", "blocks", "edges", "faces", "boundary", "defaultPatch",
      "mergePatchPairs", "castellatedMesh", "snap", "addLayers", "geometry", "castellatedMeshControls",
      "snapControls", "addLayersControls", "meshQualityControls", "mergeTolerance", "debug", "writeFlags",
      "surfaceFile", "maxCellSize", "boundaryCellSize", "boundaryCellSizeRefinementThickness", "minCellSize",
      "localRefinement", "patchCellSize", "subsetCellSize", "objectRefinements", "surfaceMeshRefinement",
      "edgeMeshRefinement", "boundaryLayers", "anisotropicSources", "renameBoundary", "workflowControls",
      "meshQualitySettings"};
  return names;
}

QString foamWordProblem(const QString &name) {
  if (name.isEmpty())
    return QObject::tr("A parameter needs a name");
  if (reservedNames().contains(name))
    return QObject::tr("“%1” is an entry of OpenFOAM's files, where the parameters are included: choose another name").arg(name);
  if (!Expression::isParameterName(name))
    return QObject::tr("“%1” cannot name a parameter: letters, digits, and _, not starting with a digit, "
                       "and not a function or constant (pi, e)")
        .arg(name);
  return {};
}

} // namespace

Table::Table(const QVector<Parameter> &parameters) : m_parameters(parameters) {
  m_results.resize(parameters.size());
  m_state.fill(Unvisited, parameters.size());
  for (int i = 0; i < parameters.size(); ++i) {
    // The first of a name counts; a second is an error of its own
    if (!m_index.contains(parameters[i].name))
      m_index.insert(parameters[i].name, i);
  }
  for (int i = 0; i < parameters.size(); ++i) {
    QStringList path;
    work(i, path);
  }
}

void Table::work(int index, QStringList &path) {
  if (m_state[index] == Done)
    return;
  const Parameter &parameter = m_parameters[index];
  Evaluated &result = m_results[index];
  if (m_state[index] == Working) {
    // A loop: each parameter in it has no value
    const int start = path.indexOf(parameter.name);
    const QStringList loop = path.mid(qMax(0, start)) + QStringList{parameter.name};
    const QString message = QObject::tr("Uses itself: %1").arg(loop.join(QStringLiteral(" → ")));
    for (const QString &name : loop) {
      const int at = m_index.value(name, -1);
      if (at >= 0 && m_results[at].error.isEmpty()) {
        m_results[at].value.reset();
        m_results[at].error = message;
      }
    }
    return;
  }
  m_state[index] = Working;
  path.append(parameter.name);
  if (m_index.value(parameter.name) != index) {
    result.error = QObject::tr("Another parameter is named %1").arg(parameter.name);
  } else if (const QString problem = foamWordProblem(parameter.name); !problem.isEmpty()) {
    result.error = problem;
  } else {
    const Expression expression = Expression::parse(parameter.expression);
    if (!expression.isValid()) {
      result.error = expression.error();
    } else {
      for (const QString &name : expression.names()) {
        const int at = m_index.value(name, -1);
        if (at >= 0)
          work(at, path);
      }
      // A loop found below already gave this one its error
      if (result.error.isEmpty()) {
        QString error;
        result.value = expression.evaluate(
            [&](const QString &name) -> std::optional<double> {
              const int at = m_index.value(name, -1);
              if (at < 0)
                return std::nullopt;
              if (!m_results[at].value) {
                error = QObject::tr("%1 has no value").arg(name);
                return std::nullopt;
              }
              return m_results[at].value;
            },
            &error);
        if (!result.value)
          result.error = error;
        const Unit given = Unit::parse(parameter.unit);
        const Unit worked = expression.unit([&](const QString &name) { return unit(name); }, &result.unitWarning);
        if (given.isKnown() && worked.isKnown() && !given.sameAs(worked) && result.unitWarning.isEmpty())
          result.unitWarning = QObject::tr("Its expression comes out in other units than %1").arg(parameter.unit);
        result.unit = given.isKnown() ? given : worked;
      }
    }
  }
  path.removeLast();
  m_state[index] = Done;
  if (result.value)
    m_order.append(parameter.name);
}

std::optional<double> Table::value(const QString &name) const {
  const int at = m_index.value(name, -1);
  return at < 0 ? std::nullopt : m_results[at].value;
}

QString Table::error(const QString &name) const {
  const int at = m_index.value(name, -1);
  return at < 0 ? QObject::tr("There is no parameter %1").arg(name) : m_results[at].error;
}

Unit Table::unit(const QString &name) const {
  const int at = m_index.value(name, -1);
  return at < 0 ? Unit() : m_results[at].unit;
}

QString Table::unitWarning(const QString &name) const {
  const int at = m_index.value(name, -1);
  return at < 0 ? QString() : m_results[at].unitWarning;
}

Evaluated Table::evaluate(const QString &text) const {
  Evaluated result;
  const Expression expression = Expression::parse(text);
  if (!expression.isValid()) {
    result.error = expression.error();
    return result;
  }
  QString error;
  result.value = expression.evaluate(
      [&](const QString &name) -> std::optional<double> {
        const int at = m_index.value(name, -1);
        if (at < 0)
          return std::nullopt;
        if (!m_results[at].value) {
          error = QObject::tr("%1 has no value: %2").arg(name, m_results[at].error);
          return std::nullopt;
        }
        return m_results[at].value;
      },
      &error);
  if (!result.value)
    result.error = error;
  result.unit = expression.unit([&](const QString &name) { return unit(name); }, &result.unitWarning);
  return result;
}

QString materialKey(const QString &material, const QString &property) {
  return kMaterialPrefix + material + QLatin1Char('#') + property;
}

QJsonValue number(const CaseSetup &setup, const QString &key) {
  if (isMeshKey(key))
    return QJsonValue(QJsonValue::Undefined);
  if (isMaterialKey(key)) {
    const Material *material = setup.material(ValueStore::keyPath(key).mid(kMaterialPrefix.size()));
    return material ? ValueStore::numberAt(material->properties, ValueStore::keyPointer(key)) : QJsonValue(QJsonValue::Undefined);
  }
  return ValueStore::numberAt(setup.values.value(ValueStore::keyPath(key)), ValueStore::keyPointer(key));
}

void setNumber(CaseSetup &setup, const QString &key, double value) {
  if (isMeshKey(key))
    return;
  if (!isMaterialKey(key)) {
    setup.values.setNumber(key, value);
    return;
  }
  const QString name = ValueStore::keyPath(key).mid(kMaterialPrefix.size());
  for (Material &material : setup.materials) {
    if (material.name == name)
      material.properties = ValueStore::withNumberAt(material.properties, ValueStore::keyPointer(key), value).toObject();
  }
}

QString wholeExpression(const QString &text) {
  const QString trimmed = text.trimmed();
  for (const char *function : {"round(", "floor(", "ceil("}) {
    if (!trimmed.startsWith(QLatin1String(function)))
      continue;
    // Its bracket closes at the end, not before more of the expression
    int depth = 0;
    for (int i = int(qstrlen(function)) - 1; i < trimmed.size(); ++i) {
      if (trimmed.at(i) == QLatin1Char('('))
        ++depth;
      else if (trimmed.at(i) == QLatin1Char(')') && --depth == 0) {
        if (i == trimmed.size() - 1)
          return trimmed;
        break;
      }
    }
  }
  return QStringLiteral("round(%1)").arg(trimmed);
}

void resolve(CaseSetup &setup) {
  const QMap<QString, QString> expressions = setup.values.expressions();
  if (expressions.isEmpty())
    return;
  const Table table(setup.parameters);
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    const Evaluated evaluated = table.evaluate(it.value());
    if (evaluated.value)
      setNumber(setup, it.key(), *evaluated.value);
  }
}

QList<Issue> problems(const CaseSetup &setup) {
  QList<Issue> issues;
  const QMap<QString, QString> expressions = setup.values.expressions();
  if (setup.parameters.isEmpty() && expressions.isEmpty())
    return issues;
  const Table table(setup.parameters);
  for (const Parameter &parameter : setup.parameters) {
    const QString error = table.error(parameter.name);
    if (!error.isEmpty())
      issues << Issue::error(QObject::tr("The parameter %1 has no value: %2").arg(parameter.name, error),
                             QStringLiteral("parameters/") + parameter.name);
    else if (const QString warning = table.unitWarning(parameter.name); !warning.isEmpty())
      issues << Issue::warning(QObject::tr("The parameter %1: %2").arg(parameter.name, warning),
                               QStringLiteral("parameters/") + parameter.name);
  }
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    // A meshing setting holds up meshing (MeshParameters::problem), not the solver's case
    if (isMeshKey(it.key()))
      continue;
    const Evaluated evaluated = table.evaluate(it.value());
    // A material's has no region of its own, so every panel shows it
    if (!evaluated.value)
      issues << Issue::error(QObject::tr("%1 = %2 has no value: %3").arg(label(it.key()), it.value(), evaluated.error),
                             isMaterialKey(it.key()) ? QString() : ValueStore::keyPath(it.key()));
  }
  return issues;
}

QList<Issue> unitWarnings(const CaseSetup &setup, const QHash<QString, QString> &expectedUnits) {
  QList<Issue> issues;
  const Table table(setup.parameters);
  const QMap<QString, QString> expressions = setup.values.expressions();
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    // Shown beside meshing's own fields
    if (isMeshKey(it.key()))
      continue;
    const QString expectedText = expectedUnits.value(it.key(), expectedUnits.value(ValueStore::keyPath(it.key())));
    const QString target = isMaterialKey(it.key()) ? QString() : ValueStore::keyPath(it.key());
    const Unit expected = Unit::parse(expectedText);
    if (!expected.isKnown())
      continue;
    const Evaluated evaluated = table.evaluate(it.value());
    if (!evaluated.unitWarning.isEmpty()) {
      issues << Issue::warning(QObject::tr("%1 = %2: %3").arg(label(it.key()), it.value(), evaluated.unitWarning),
                               target);
    } else if (evaluated.unit.isKnown() && !evaluated.unit.sameAs(expected)) {
      issues << Issue::warning(
          QObject::tr("%1 = %2 is not in %3, the setting's unit: the number is used as it is").arg(label(it.key()), it.value(), expectedText),
          target);
    }
  }
  return issues;
}

QStringList usersOf(const CaseSetup &setup, const QString &name) {
  QStringList users;
  for (const Parameter &parameter : setup.parameters) {
    if (parameter.name != name && Expression::parse(parameter.expression).names().contains(name))
      users << QStringLiteral("parameter:") + parameter.name;
  }
  const QMap<QString, QString> expressions = setup.values.expressions();
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    if (Expression::parse(it.value()).names().contains(name))
      users << it.key();
  }
  return users;
}

QString nameProblem(const CaseSetup &setup, const QString &name, const QString &except) {
  if (const QString problem = foamWordProblem(name); !problem.isEmpty())
    return problem;
  if (name != except && setup.parameter(name))
    return QObject::tr("A parameter is named %1 already").arg(name);
  return {};
}

bool rename(CaseSetup &setup, const QString &from, const QString &to, QString *error) {
  if (from == to)
    return true;
  const QString problem = nameProblem(setup, to, from);
  if (!problem.isEmpty() || !setup.parameter(from)) {
    if (error)
      *error = problem.isEmpty() ? QObject::tr("There is no parameter %1").arg(from) : problem;
    return false;
  }
  for (Parameter &parameter : setup.parameters) {
    if (parameter.name == from)
      parameter.name = to;
    parameter.expression = Expression::renamed(parameter.expression, from, to);
  }
  const QMap<QString, QString> expressions = setup.values.expressions();
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it)
    setup.values.setExpression(it.key(), Expression::renamed(it.value(), from, to));
  return true;
}

QString label(const QString &key) {
  if (key.startsWith(QLatin1String("parameter:")))
    return QObject::tr("Parameter %1").arg(key.mid(10));
  if (isMaterialKey(key))
    return ValueStore::keyPath(key).mid(kMaterialPrefix.size()) + QStringLiteral(" › ") + ValueStore::keyPointer(key);
  if (isMeshKey(key)) {
    QStringList parts = ValueStore::keyPointer(key).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString text = ValueStore::keyPath(key).mid(kMeshPrefix.size());
    bool index = false;
    const int axis = parts.isEmpty() ? -1 : parts.last().toInt(&index);
    if (index && axis < 3)
      parts.removeLast();
    parts.removeAll(QStringLiteral("patchMesh"));
    // A list's item by its place, counted from 1
    for (const QString &part : parts) {
      bool item = false;
      const int at = part.toInt(&item);
      text += QStringLiteral(" › ") + (item ? QString::number(at + 1) : part);
    }
    return index && axis < 3 ? text + QStringLiteral(" (%1)").arg(QChar(u'x' + axis)) : text;
  }
  QStringList segments = ScopePath::split(ValueStore::keyPath(key));
  // regions/<r>/… → <r> › …, leaving out the words that only structure the path
  if (segments.size() > 2 && segments.first() == QLatin1String("regions"))
    segments.removeFirst();
  if (segments.size() > 2 && segments.first() == QLatin1String("case"))
    segments.removeFirst();
  segments.removeAll(QStringLiteral("patches"));
  segments.removeAll(QStringLiteral("modules"));
  for (QString &segment : segments) {
    if (segment.startsWith(QLatin1String("addons.")))
      segment = segment.mid(7);
  }
  QString text = segments.join(QStringLiteral(" › "));
  const QStringList pointer = ValueStore::keyPointer(key).split(QLatin1Char('/'), Qt::SkipEmptyParts);
  if (!pointer.isEmpty()) {
    bool index = false;
    const int at = pointer.last().toInt(&index);
    if (index && at >= 0 && at < 3)
      text += QStringLiteral(" (%1)").arg(QChar(u'x' + at));
    else if (index)
      text += QStringLiteral(" [%1]").arg(at);
  }
  return text;
}

} // namespace Parameters

// PhysicsSetup's parameters: the Parameters window's list, edits, and files, and the
// settings given by an expression (Parameters.h, ParameterReferences.h)
#include "PhysicsSetup.h"

#include "../ProjectManager.h"
#include "MeshParameters.h"
#include "solvers/ParameterReferences.h"
#include "solvers/scope/Expression.h"
#include "solvers/scope/Parameters.h"
#include "solvers/scope/ScopePath.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

#include <cmath>

namespace {

QVariant valueOf(const std::optional<double> &value) { return value ? QVariant(*value) : QVariant(); }

QVector<Parameter> parametersOf(const QString &rows) {
  QVector<Parameter> parameters;
  for (const QJsonValue &row : QJsonDocument::fromJson(rows.toUtf8()).array())
    parameters.append(Parameter::fromJson(row.toObject()));
  return parameters;
}

// One field of a CSV row, quoted where it has to be
QString csvField(const QString &text) {
  if (!text.contains(QRegularExpression(QStringLiteral("[\",\\n]"))))
    return text;
  return QLatin1Char('"') + QString(text).replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
}

QList<QStringList> csvRows(const QString &text) {
  QList<QStringList> rows;
  QStringList row;
  QString field;
  bool quoted = false;
  for (int i = 0; i < text.size(); ++i) {
    const QChar c = text.at(i);
    if (quoted) {
      if (c == QLatin1Char('"') && i + 1 < text.size() && text.at(i + 1) == QLatin1Char('"')) {
        field += c;
        ++i;
      } else if (c == QLatin1Char('"')) {
        quoted = false;
      } else {
        field += c;
      }
    } else if (c == QLatin1Char('"')) {
      quoted = true;
    } else if (c == QLatin1Char(',')) {
      row << field;
      field.clear();
    } else if (c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
      if (c == QLatin1Char('\r') && i + 1 < text.size() && text.at(i + 1) == QLatin1Char('\n'))
        ++i;
      row << field;
      field.clear();
      if (!(row.size() == 1 && row.first().isEmpty()))
        rows << row;
      row.clear();
    } else {
      field += c;
    }
  }
  if (!field.isEmpty() || !row.isEmpty()) {
    row << field;
    rows << row;
  }
  return rows;
}

// Every {path, unit} of the views, for the settings' units
void collectUnits(const QVariant &value, QHash<QString, QString> &units) {
  if (value.typeId() == QMetaType::QVariantMap) {
    const QVariantMap map = value.toMap();
    const QString path = map.value(QStringLiteral("path")).toString();
    const QString unit = map.value(QStringLiteral("unit")).toString();
    if (!path.isEmpty() && !unit.isEmpty() && !units.contains(path))
      units.insert(path, unit);
    for (const QVariant &item : map)
      collectUnits(item, units);
  } else if (value.typeId() == QMetaType::QVariantList) {
    for (const QVariant &item : value.toList())
      collectUnits(item, units);
  }
}

} // namespace

void PhysicsSetup::forgetExpressions() {
  m_parameterList.reset();
  m_expressionSettings.reset();
  ++m_expressionRevision;
}

QVariantList PhysicsSetup::parameterList() const {
  if (m_parameterList)
    return *m_parameterList;
  const CaseSetup &setup = m_project->caseModel().setup;
  const Parameters::Table table(setup.parameters);
  QVariantList list;
  for (const Parameter &parameter : setup.parameters) {
    QVariantMap row = parameter.toJson().toVariantMap();
    row.insert(QStringLiteral("value"), valueOf(table.value(parameter.name)));
    row.insert(QStringLiteral("error"), table.error(parameter.name));
    row.insert(QStringLiteral("unitWarning"), table.unitWarning(parameter.name));
    row.insert(QStringLiteral("users"), parameterUsers(parameter.name));
    list.append(row);
  }
  m_parameterList = list;
  return list;
}

QVariantList PhysicsSetup::expressionSettings() const {
  if (m_expressionSettings)
    return *m_expressionSettings;
  const CaseSetup &setup = m_project->caseModel().setup;
  const Parameters::Table table(setup.parameters);
  QVariantList list;
  const QMap<QString, QString> expressions = setup.values.expressions();
  const EffectiveCase found = expressions.isEmpty() || !hasSolver() ? EffectiveCase() : effective();
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    const Parameters::Evaluated evaluated = table.evaluate(it.value());
    const QString path = ValueStore::keyPath(it.key());
    list.append(QVariantMap{{QStringLiteral("key"), it.key()},
                            {QStringLiteral("path"), ValueStore::keyPath(it.key())},
                            {QStringLiteral("pointer"), ValueStore::keyPointer(it.key())},
                            {QStringLiteral("label"), Parameters::label(it.key())},
                            {QStringLiteral("expression"), it.value()},
                            {QStringLiteral("value"), valueOf(evaluated.value)},
                            {QStringLiteral("error"), evaluated.error},
                            {QStringLiteral("unitWarning"), Parameters::isMeshKey(it.key())
                                                                ? MeshParameters::unitWarning(m_project->caseModel(), it.key())
                                                                : QString()},
                            {QStringLiteral("dormant"), hasSolver() && setup.values.contains(path) && !found.applies(path)}});
  }
  m_expressionSettings = list;
  return list;
}

QString PhysicsSetup::expressionKeyOf(const CaseSetup &setup, const QString &path, const QString &pointer) const {
  const QString property = path.section(QLatin1Char('/'), -1);
  const QString owner = path.section(QLatin1Char('/'), 0, -2);
  if (!Parameters::isMeshKey(path) && owner.endsWith(QLatin1String("/material")))
    return Parameters::materialKey(setup.values.value(owner).toString(), property);
  return ValueStore::expressionKey(path, pointer);
}

QString PhysicsSetup::settingUnit(const QString &path, const QString &pointer) const {
  return Parameters::isMeshKey(path) ? MeshParameters::unit(ValueStore::expressionKey(path, pointer)) : QString();
}

QVariant PhysicsSetup::expressionAt(const QString &path, const QString &pointer) const {
  const QString key = expressionKeyOf(m_project->caseModel().setup, path, pointer);
  if (!m_project->caseModel().setup.values.expressions().contains(key))
    return {};
  for (const QVariant &setting : expressionSettings()) {
    if (setting.toMap().value(QStringLiteral("key")).toString() == key)
      return setting;
  }
  return {};
}

QString PhysicsSetup::prepareSetting(CaseSetup &setup, const QString &path, const QString &pointer, const QString &current) const {
  if (Parameters::isMeshKey(path) || Parameters::isMaterialKey(path))
    return ValueStore::expressionKey(path, pointer);
  if (const QString owner = path.section(QLatin1Char('/'), 0, -2); owner.endsWith(QLatin1String("/material"))) {
    const QString name = ownMaterial(setup, owner.section(QLatin1Char('/'), 0, -2));
    return name.isEmpty() ? QString() : Parameters::materialKey(name, path.section(QLatin1Char('/'), -1));
  }
  // A setting at its default starts from the value shown
  if (!setup.values.contains(path) && !current.trimmed().isEmpty()) {
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray("[") + current.toUtf8() + QByteArray("]"));
    if (document.isArray() && document.array().size() == 1)
      setup.values.set(path, document.array().first());
  }
  return ValueStore::expressionKey(path, pointer);
}

QVariantList PhysicsSetup::evaluateParameters(const QString &rows) const {
  const QVector<Parameter> parameters = parametersOf(rows);
  const Parameters::Table table(parameters);
  QVariantList list;
  QSet<QString> seen;
  for (const Parameter &parameter : parameters) {
    QString error = table.error(parameter.name);
    const QString nameProblem = Parameters::nameProblem(CaseSetup(), parameter.name);
    if (seen.contains(parameter.name))
      error = tr("Another parameter is named %1").arg(parameter.name);
    seen.insert(parameter.name);
    list.append(QVariantMap{{QStringLiteral("name"), parameter.name},
                            {QStringLiteral("nameError"), !nameProblem.isEmpty() || error.startsWith(tr("Another parameter"))},
                            {QStringLiteral("value"), valueOf(table.value(parameter.name))},
                            {QStringLiteral("error"), error},
                            {QStringLiteral("unitWarning"), table.unitWarning(parameter.name)}});
  }
  return list;
}

QString PhysicsSetup::setParametersJson(const QString &rows) {
  const QJsonArray array = QJsonDocument::fromJson(rows.toUtf8()).array();
  CaseSetup setup = m_project->caseModel().setup;
  QVector<Parameter> parameters;
  QHash<QString, QString> renames;
  QSet<QString> names;
  for (const QJsonValue &value : array) {
    const QJsonObject row = value.toObject();
    const Parameter parameter = Parameter::fromJson(row);
    if (const QString problem = Parameters::nameProblem(CaseSetup(), parameter.name); !problem.isEmpty())
      return problem;
    if (names.contains(parameter.name))
      return tr("Two parameters are named %1").arg(parameter.name);
    names.insert(parameter.name);
    const QString was = row.value(QStringLiteral("was")).toString();
    if (!was.isEmpty() && was != parameter.name)
      renames.insert(was, parameter.name);
    parameters.append(parameter);
  }
  // Uses of a renamed parameter follow it, through names no parameter has, so two that
  // swap names stay apart
  if (!renames.isEmpty()) {
    const auto renameAll = [&](const std::function<QString(QString)> &rename) {
      for (Parameter &parameter : parameters)
        parameter.expression = rename(parameter.expression);
      const QMap<QString, QString> expressions = setup.values.expressions();
      for (auto it = expressions.cbegin(); it != expressions.cend(); ++it)
        setup.values.setExpression(it.key(), rename(it.value()));
    };
    QHash<QString, QString> temporary;
    int index = 0;
    for (auto it = renames.cbegin(); it != renames.cend(); ++it)
      temporary.insert(it.key(), QStringLiteral("stormRenamed%1x").arg(index++));
    renameAll([&](QString text) {
      for (auto it = temporary.cbegin(); it != temporary.cend(); ++it)
        text = Expression::renamed(text, it.key(), it.value());
      return text;
    });
    renameAll([&](QString text) {
      for (auto it = temporary.cbegin(); it != temporary.cend(); ++it)
        text = Expression::renamed(text, it.value(), renames.value(it.key()));
      return text;
    });
  }
  if (parameters == setup.parameters && renames.isEmpty())
    return {};
  setup.parameters = parameters;
  store(setup, false);
  return {};
}

void PhysicsSetup::beginParameterEdit() {
  m_parameterSnapshot = m_project->caseModel().setup;
  m_parameterEditing = true;
}

void PhysicsSetup::cancelParameterEdit() {
  if (!m_parameterEditing)
    return;
  m_parameterEditing = false;
  CaseSetup setup = m_project->caseModel().setup;
  // Only what the window changes goes back: parameters and expressions
  setup.parameters = m_parameterSnapshot.parameters;
  setup.values.setExpressionsFromJson(m_parameterSnapshot.values.expressionsToJson());
  if (setup == m_project->caseModel().setup)
    return;
  store(setup, false);
}

QVariantMap PhysicsSetup::evaluate(const QString &expression) const {
  const Parameters::Evaluated evaluated = Parameters::Table(m_project->caseModel().setup.parameters).evaluate(expression);
  return {{QStringLiteral("value"), valueOf(evaluated.value)},
          {QStringLiteral("error"), evaluated.error},
          {QStringLiteral("unitWarning"), evaluated.unitWarning}};
}

QVariantMap PhysicsSetup::expressionsAt(const QString &path) const {
  const CaseSetup &setup = m_project->caseModel().setup;
  const Parameters::Table table(setup.parameters);
  QVariantMap map;
  const QMap<QString, QString> expressions = setup.values.expressions(path);
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    if (ValueStore::keyPath(it.key()) != path)
      continue;
    const Parameters::Evaluated evaluated = table.evaluate(it.value());
    map.insert(ValueStore::keyPointer(it.key()), QVariantMap{{QStringLiteral("expression"), it.value()},
                                                              {QStringLiteral("value"), valueOf(evaluated.value)},
                                                              {QStringLiteral("error"), evaluated.error}});
  }
  return map;
}

QString PhysicsSetup::setValueExpression(const QString &path, const QString &pointer, const QString &text, const QString &current,
                                         bool whole, double minimum) {
  const QString trimmed = text.trimmed();
  if (trimmed.isEmpty())
    return tr("An expression or a number is needed");
  const Expression expression = Expression::parse(trimmed);
  if (!expression.isValid())
    return expression.error();
  CaseSetup setup = m_project->caseModel().setup;
  const Parameters::Evaluated evaluated = Parameters::Table(setup.parameters).evaluate(trimmed);
  if (!evaluated.value)
    return evaluated.error;
  double value = *evaluated.value;
  // A whole setting's, edited in the Parameters window, which does not say what it is of
  const QString previous = setup.values.expression(ValueStore::expressionKey(path, pointer));
  if (previous.startsWith(QLatin1String("round(")) && Parameters::wholeExpression(previous) == previous)
    whole = true;
  if (whole) {
    if (std::abs(value - std::round(value)) > 1e-9 * std::max(1.0, std::abs(value)))
      return tr("A whole number is needed, and this is %1: round(%2) gives one").arg(value).arg(trimmed);
    value = std::round(value);
  }
  if (value < minimum)
    return tr("At least %1 is needed, and this is %2").arg(minimum).arg(value);
  const QString key = prepareSetting(setup, path, pointer, current);
  if (key.isEmpty())
    return tr("This setting has no number to give");
  // A number alone is a number: no expression to keep
  const QString kept = expression.isNumber() ? QString() : whole ? Parameters::wholeExpression(trimmed) : trimmed;
  if (Parameters::isMeshKey(key)) {
    CaseModel model = m_project->caseModel();
    MeshParameters::setNumber(model, key, value);
    if (!MeshParameters::number(model, key).isDouble())
      return tr("This setting has no number to give");
  }
  Parameters::setNumber(setup, key, value);
  setup.values.setExpression(key, kept);
  if (Parameters::isMeshKey(key) && kept.isEmpty()) {
    m_project->setSetup(setup);
    m_project->setMeshNumber(key, value);
    store(m_project->caseModel().setup, false);
    return {};
  }
  if (setup == m_project->caseModel().setup)
    return {};
  store(setup, true);
  return {};
}

QString PhysicsSetup::makeParameter(const QString &name, const QString &path, const QString &pointer, const QString &unit,
                                    const QString &current, bool whole) {
  CaseSetup setup = m_project->caseModel().setup;
  if (const QString problem = Parameters::nameProblem(setup, name); !problem.isEmpty())
    return problem;
  const QString key = prepareSetting(setup, path, pointer, current);
  QJsonValue number = Parameters::isMeshKey(key) ? MeshParameters::number(m_project->caseModel(), key) : Parameters::number(setup, key);
  // A meshing setting can be automatic, which it keeps as 0: the number it shows
  if (bool isNumber = false; Parameters::isMeshKey(key)) {
    const double shown = current.toDouble(&isNumber);
    if (isNumber)
      number = shown;
  }
  if (key.isEmpty() || !number.isDouble())
    return tr("This setting has no number to name");
  Parameter parameter;
  parameter.name = name;
  parameter.expression = QString::number(number.toDouble(), 'g', 12);
  parameter.unit = Unit::parse(unit).isKnown() ? unit : QString();
  setup.parameters.append(parameter);
  setup.values.setExpression(key, whole ? Parameters::wholeExpression(name) : name);
  store(setup, true);
  return {};
}

QString PhysicsSetup::suggestParameterName(const QString &path, const QString &pointer) const {
  const CaseSetup &setup = m_project->caseModel().setup;
  QStringList segments = ScopePath::split(path);
  segments.removeAll(QStringLiteral("material"));
  if (Parameters::isMeshKey(path)) {
    // blockMesh#max/0 → max_x, snappyHexMesh#patchMesh/wing/levelMax → levelMax_wing
    segments = pointer.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    segments.removeAll(QStringLiteral("patchMesh"));
    bool index = false;
    const int axis = segments.isEmpty() ? -1 : segments.last().toInt(&index);
    if (index && axis < 3)
      segments = {QString(QChar(u'x' + axis)), segments.value(segments.size() - 2)};
  }
  // The setting and what it belongs to: regions/fluid/patches/inlet/U/value → U_inlet
  segments.removeAll(QStringLiteral("value"));
  QString base;
  if (segments.size() >= 2)
    base = segments.last() + QLatin1Char('_') + segments.at(segments.size() - 2);
  else if (!segments.isEmpty())
    base = segments.last();
  base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")), QStringLiteral("_"));
  if (base.isEmpty() || base.at(0).isDigit())
    base.prepend(QLatin1Char('p'));
  if (!Parameters::nameProblem(setup, base).isEmpty())
    base += QStringLiteral("_1");
  QString name = base;
  for (int i = 2; !Parameters::nameProblem(setup, name).isEmpty() && i < 1000; ++i)
    name = base.left(base.size() - 2) + QStringLiteral("_%1").arg(i);
  return name;
}

QVariantList PhysicsSetup::parameterUsers(const QString &name) const {
  QVariantList list;
  for (const QString &key : Parameters::usersOf(m_project->caseModel().setup, name))
    list.append(QVariantMap{{QStringLiteral("key"), key},
                            {QStringLiteral("label"), Parameters::label(key)},
                            {QStringLiteral("path"), key.startsWith(QLatin1String("parameter:")) ? QString() : ValueStore::keyPath(key)}});
  return list;
}

QString PhysicsSetup::exportParameters(const QUrl &file) const {
  const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
  const CaseSetup &setup = m_project->caseModel().setup;
  const Parameters::Table table(setup.parameters);
  QByteArray bytes;
  if (path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
    QJsonArray array;
    for (const Parameter &parameter : setup.parameters) {
      QJsonObject row = parameter.toJson();
      if (const auto value = table.value(parameter.name))
        row.insert(QStringLiteral("value"), *value);
      array.append(row);
    }
    bytes = QJsonDocument(QJsonObject{{QStringLiteral("parameters"), array}}).toJson();
  } else if (path.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive)) {
    QStringList lines{QStringLiteral("Name,Expression,Value,Unit,Comment,Key")};
    for (const Parameter &parameter : setup.parameters) {
      const auto value = table.value(parameter.name);
      lines << QStringList{csvField(parameter.name), csvField(parameter.expression),
                           value ? QString::number(*value, 'g', 12) : QString(), csvField(parameter.unit),
                           csvField(parameter.comment), parameter.key ? QStringLiteral("yes") : QString()}
                   .join(QLatin1Char(','));
    }
    bytes = (lines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();
  } else {
    // An OpenFOAM dictionary, as the case's own
    bytes = ParameterReferences::parametersFile(setup, ParameterReferences::syntaxFor(*m_adapter));
  }
  QSaveFile out(path);
  if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
    return tr("Could not write %1: %2").arg(QFileInfo(path).fileName(), out.errorString());
  return {};
}

QVariantMap PhysicsSetup::readParametersFile(const QUrl &file) const {
  const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
  QFile in(path);
  if (!in.open(QIODevice::ReadOnly))
    return {{QStringLiteral("error"), tr("Could not read %1: %2").arg(QFileInfo(path).fileName(), in.errorString())}};
  const QByteArray bytes = in.readAll();
  QVector<Parameter> parameters;
  QStringList problems;
  if (path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
    const QJsonDocument document = QJsonDocument::fromJson(bytes);
    const QJsonArray array = document.isArray() ? document.array() : document.object().value(QStringLiteral("parameters")).toArray();
    for (const QJsonValue &row : array)
      parameters.append(Parameter::fromJson(row.toObject()));
    if (array.isEmpty())
      problems << tr("No parameters in this JSON: a list of {name, expression, unit, comment}, or {\"parameters\": [...]}");
  } else if (path.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive)) {
    QList<QStringList> rows = csvRows(QString::fromUtf8(bytes));
    // Columns by the header's names, else Name, Expression, Unit, Comment
    QHash<QString, int> column{{QStringLiteral("name"), 0}, {QStringLiteral("expression"), 1}, {QStringLiteral("unit"), 2},
                               {QStringLiteral("comment"), 3}, {QStringLiteral("key"), -1}};
    if (!rows.isEmpty() && rows.first().contains(QStringLiteral("Name"), Qt::CaseInsensitive)) {
      const QStringList header = rows.takeFirst();
      for (auto it = column.begin(); it != column.end(); ++it)
        it.value() = -1;
      for (int i = 0; i < header.size(); ++i) {
        const QString name = header.at(i).trimmed().toLower();
        if (column.contains(name))
          column[name] = i;
        else if (name == QLatin1String("value") && column.value(QStringLiteral("expression")) < 0)
          column[QStringLiteral("expression")] = i;
      }
    }
    const auto at = [&](const QStringList &row, const QString &name) {
      const int index = column.value(name, -1);
      return index >= 0 && index < row.size() ? row.at(index).trimmed() : QString();
    };
    for (const QStringList &row : rows) {
      Parameter parameter;
      parameter.name = at(row, QStringLiteral("name"));
      parameter.expression = at(row, QStringLiteral("expression"));
      parameter.unit = at(row, QStringLiteral("unit"));
      parameter.comment = at(row, QStringLiteral("comment"));
      const QString key = at(row, QStringLiteral("key")).toLower();
      parameter.key = key == QLatin1String("yes") || key == QLatin1String("true") || key == QLatin1String("1");
      if (!parameter.name.isEmpty())
        parameters.append(parameter);
    }
  } else {
    parameters = ParameterReferences::read(bytes, &problems);
  }
  QVariantList rows;
  for (const Parameter &parameter : parameters)
    rows.append(parameter.toJson().toVariantMap());
  return {{QStringLiteral("rows"), rows}, {QStringLiteral("error"), problems.join(QLatin1Char('\n'))}};
}

QStringList PhysicsSetup::expressionWords() const {
  QStringList words;
  for (const Parameter &parameter : m_project->caseModel().setup.parameters)
    words << parameter.name;
  return words + Expression::functions() + QStringList{QStringLiteral("pi"), QStringLiteral("e")};
}

QHash<QString, QString> PhysicsSetup::expectedUnits() const {
  QHash<QString, QString> units;
  if (m_project->caseModel().setup.values.expressions().isEmpty())
    return units;
  m_collectingUnits = true;
  for (const RegionScope &region : m_project->caseModel().setup.tree.regions)
    collectUnits(regionView(region.name), units);
  collectUnits(runControls(), units);
  m_collectingUnits = false;
  // A material's property, under the key of its material
  const CaseSetup &setup = m_project->caseModel().setup;
  QHash<QString, QString> materials;
  for (auto it = units.cbegin(); it != units.cend(); ++it) {
    if (it.key().section(QLatin1Char('/'), -2, -2) == QLatin1String("material"))
      materials.insert(expressionKeyOf(setup, it.key(), {}), it.value());
  }
  units.insert(materials);
  return units;
}

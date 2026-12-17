#include "ParameterReferences.h"

#include "../DictRenderer.h"
#include "ForkAdapter.h"
#include "ISolver.h"
#include "scope/Parameters.h"

#include <QRegularExpression>

#include <cmath>
#include <iterator>

namespace ParameterReferences {

namespace {

// Numbers no setting has, one for each setting given by an expression of parameters
constexpr qint64 kSentinelBase = 271828001;

struct Word {
  int start;
  int length;
};

// The text split into words, each bracket and semicolon one of its own
QVector<Word> words(const QString &text) {
  QVector<Word> list;
  int i = 0;
  const int size = int(text.size());
  while (i < size) {
    const QChar c = text.at(i);
    if (c.isSpace()) {
      ++i;
      continue;
    }
    if (QStringLiteral("(){}[];").contains(c)) {
      list.append({i, 1});
      ++i;
      continue;
    }
    int end = i;
    while (end < size && !text.at(end).isSpace() && !QStringLiteral("(){}[];").contains(text.at(end)))
      ++end;
    list.append({i, end - i});
    i = end;
  }
  return list;
}

QString reference(const QString &expressionText, bool negated, Expression::Syntax syntax) {
  const Expression expression = Expression::parse(expressionText);
  if (expression.isName() && !negated)
    return QLatin1Char('$') + expression.text();
  QString inner = expression.foam(syntax);
  if (negated)
    inner = QStringLiteral("-(%1)").arg(inner);
  return (syntax == Expression::Syntax::Eval ? QStringLiteral("#eval \"%1\"") : QStringLiteral("#calc \"%1\"")).arg(inner);
}

// After the header's closing line, where a file's own entries start
QString withInclude(const QString &text) {
  static const QString separator = QStringLiteral("// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //\n\n");
  const int at = int(text.indexOf(separator));
  if (at < 0)
    return kInclude + QStringLiteral("\n\n") + text;
  const int after = at + int(separator.size());
  return text.left(after) + kInclude + QStringLiteral("\n\n") + text.mid(after);
}

QString commentOf(const Parameter &parameter, const std::optional<double> &value, bool showValue) {
  QStringList parts;
  if (showValue && value)
    parts << QStringLiteral("= ") + foamNumber(*value);
  if (!parameter.unit.isEmpty())
    parts << QLatin1Char('[') + parameter.unit + QLatin1Char(']');
  if (!parameter.comment.isEmpty())
    parts << QString(parameter.comment).replace(QLatin1Char('\n'), QLatin1Char(' '));
  return parts.isEmpty() ? QString() : QStringLiteral(" // ") + parts.join(QLatin1Char(' '));
}

// An expression as OpenFOAM writes it, in STORM's syntax: $x, ${x}, and scalar($x) are x,
// pi() is pi, mag() is abs()
QString fromFoam(QString text) {
  static const QRegularExpression scalarName(QStringLiteral(R"(scalar\(\s*\$\{?([A-Za-z_][A-Za-z0-9_]*)\}?\s*\))"));
  static const QRegularExpression bracedName(QStringLiteral(R"(\$\{([A-Za-z_][A-Za-z0-9_]*)\})"));
  static const QRegularExpression plainName(QStringLiteral(R"(\$([A-Za-z_][A-Za-z0-9_]*))"));
  static const QRegularExpression pi(QStringLiteral(R"(\bpi\(\s*\))"));
  static const QRegularExpression mag(QStringLiteral(R"(\bmag\()"));
  text.replace(scalarName, QStringLiteral("\\1"));
  text.replace(bracedName, QStringLiteral("\\1"));
  text.replace(plainName, QStringLiteral("\\1"));
  text.replace(pi, QStringLiteral("pi"));
  text.replace(mag, QStringLiteral("abs("));
  return text.trimmed();
}

// Two expressions that read the same, whatever their spacing and 2 or 2.0
bool sameExpression(const QString &a, const QString &b) {
  const Expression first = Expression::parse(a);
  const Expression second = Expression::parse(b);
  if (!first.isValid() || !second.isValid())
    return a.trimmed() == b.trimmed();
  return first.foam(Expression::Syntax::Calc) == second.foam(Expression::Syntax::Calc);
}

} // namespace

Expression::Syntax syntaxFor(const IForkAdapter &adapter) {
  return adapter.supports(QStringLiteral("dictionary:eval")) ? Expression::Syntax::Eval : Expression::Syntax::Calc;
}

bool any(const CaseSetup &setup) { return !setup.parameters.isEmpty(); }

QByteArray parametersFile(const CaseSetup &setup, Expression::Syntax syntax) {
  DictFile file;
  file.path = kFile;
  file.location = QStringLiteral("system");
  QString text = QString::fromUtf8(renderFoamDictionary(file));
  const QString end = QStringLiteral("\n// ************************************************************************* //\n");
  const int at = int(text.lastIndexOf(end));
  QString entries = QStringLiteral(
      "// The project's parameters, which the case's files include: edit them here or in STORM.\n"
      "// A setting given by an expression of them is written as $name, or as the expression.\n\n");
  const Parameters::Table table(setup.parameters);
  QStringList written;
  // Each after those it uses, then any that cannot be worked out, as they are
  QStringList order = table.order();
  for (const Parameter &parameter : setup.parameters) {
    if (!order.contains(parameter.name))
      order << parameter.name;
  }
  for (const QString &name : order) {
    const Parameter *parameter = setup.parameter(name);
    if (!parameter || written.contains(name))
      continue;
    written << name;
    const Expression expression = Expression::parse(parameter->expression);
    const bool number = expression.isValid() && expression.names().isEmpty() && expression.isNumber();
    const QString value = number ? foamNumber(*expression.evaluate({}))
                          : expression.isValid() ? reference(parameter->expression, false, syntax)
                                                 : QStringLiteral("\"%1\"").arg(parameter->expression);
    // A plain reference to another parameter is an expression too: $x alone
    entries += name.leftJustified(15) + QLatin1Char(' ') + value + QLatin1Char(';') +
               commentOf(*parameter, table.value(name), !number) + QLatin1Char('\n');
  }
  text.insert(at < 0 ? text.size() : at, entries);
  return text.toUtf8();
}

QMap<QString, QByteArray> render(const ISolver &solver, const CaseSetup &setup, const DictBuilder &files,
                                 Expression::Syntax syntax, QStringList *referencing) {
  QMap<QString, QByteArray> texts;
  for (const QString &path : files.paths())
    texts.insert(path, renderFoamDictionary(*files.find(path)));

  // Meshing's are written by meshing (MeshParameters)
  QMap<QString, QString> following = followers(setup);
  for (auto it = following.begin(); it != following.end();)
    it = Parameters::isMeshKey(it.key()) ? following.erase(it) : std::next(it);
  if (following.isEmpty())
    return texts;

  CaseSetup marked = setup;
  const QHash<qint64, QString> marks = sentinels(following.keys());
  for (auto it = marks.cbegin(); it != marks.cend(); ++it)
    Parameters::setNumber(marked, it.value(), double(it.key()));
  DictBuilder markedFiles;
  solver.preview(solver.interpret(marked), markedFiles);

  const auto valueOf = [&setup](const QString &key) -> std::optional<double> {
    const QJsonValue number = Parameters::number(setup, key);
    return number.isDouble() ? std::optional<double>(number.toDouble()) : std::nullopt;
  };
  for (const QString &path : files.paths()) {
    const DictFile *markedFile = markedFiles.find(path);
    if (!markedFile)
      continue;
    const QByteArray plain = texts.value(path);
    const QByteArray referring = withReferences(plain, renderFoamDictionary(*markedFile), following, marks, valueOf, syntax);
    if (referring == plain)
      continue;
    texts.insert(path, referring);
    if (referencing)
      referencing->append(path);
  }
  return texts;
}

QMap<QString, QString> followers(const CaseSetup &setup) {
  QMap<QString, QString> found;
  const QMap<QString, QString> expressions = setup.values.expressions();
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    const Expression expression = Expression::parse(it.value());
    if (expression.isValid() && !expression.names().isEmpty())
      found.insert(it.key(), it.value());
  }
  return found;
}

QHash<qint64, QString> sentinels(const QStringList &keys) {
  QHash<qint64, QString> marks;
  qint64 next = kSentinelBase;
  for (const QString &key : keys) {
    marks.insert(next, key);
    next += 2;
  }
  return marks;
}

QByteArray withReferences(const QByteArray &plainText, const QByteArray &markedBytes, const QMap<QString, QString> &followers,
                          const QHash<qint64, QString> &sentinels, const std::function<std::optional<double>(const QString &)> &valueOf,
                          Expression::Syntax syntax) {
  if (plainText == markedBytes)
    return plainText;
  const QString text = QString::fromUtf8(plainText);
  const QString markedText = QString::fromUtf8(markedBytes);
  const QVector<Word> plain = words(text);
  const QVector<Word> marks = words(markedText);
  // Words that do not line up: the numbers stay
  if (plain.size() != marks.size())
    return plainText;
  QString result = text;
  bool referenced = false;
  for (int i = int(plain.size()) - 1; i >= 0; --i) {
    const QStringView original = QStringView(text).mid(plain[i].start, plain[i].length);
    const QStringView mark = QStringView(markedText).mid(marks[i].start, marks[i].length);
    if (original == mark)
      continue;
    bool isMark = false;
    const double marking = mark.toDouble(&isMark);
    const bool negated = marking < 0;
    const QString key = isMark ? sentinels.value(qint64(std::llround(std::abs(marking)))) : QString();
    if (key.isEmpty())
      continue;
    // The number there is the setting's: not one worked out from it
    const std::optional<double> value = valueOf(key);
    bool isNumber = false;
    const double written = original.toDouble(&isNumber);
    if (!value || !isNumber || std::abs(written - (negated ? -*value : *value)) > 1e-11 * std::abs(*value))
      continue;
    result.replace(plain[i].start, plain[i].length, reference(followers.value(key), negated, syntax));
    referenced = true;
  }
  return referenced ? withInclude(result).toUtf8() : plainText;
}

QVector<Parameter> read(const QByteArray &bytes, QStringList *problems) {
  QVector<Parameter> parameters;
  const QString text = QString::fromUtf8(bytes);
  // The header's dictionary, then the entries, one a line
  int start = int(text.indexOf(QLatin1String("FoamFile")));
  if (start >= 0) {
    const int close = int(text.indexOf(QLatin1Char('}'), start));
    start = close < 0 ? 0 : close + 1;
  } else {
    start = 0;
  }
  static const QRegularExpression entry(
      QStringLiteral(R"re(^\s*([A-Za-z_][A-Za-z0-9_]*)\s+(#eval\s*"([^"]*)"|#eval\s*\{([^}]*)\}|#calc\s*"([^"]*)"|\$\{?[A-Za-z_][A-Za-z0-9_]*\}?|[-+0-9.eE]+)\s*;\s*(//(.*))?$)re"));
  static const QRegularExpression unitAndComment(QStringLiteral(R"(^\s*(=\s*\S+\s*)?(\[([^\]]*)\])?\s*(.*)$)"));
  for (const QString &rawLine : text.mid(start).split(QLatin1Char('\n'))) {
    const QString line = rawLine.trimmed();
    if (line.isEmpty() || line.startsWith(QLatin1String("//")) || line.startsWith(QLatin1Char('#')))
      continue;
    const QRegularExpressionMatch match = entry.match(line);
    if (!match.hasMatch()) {
      if (problems)
        problems->append(line);
      continue;
    }
    Parameter parameter;
    parameter.name = match.captured(1);
    QString value = match.captured(3);
    if (value.isEmpty())
      value = match.captured(4);
    if (value.isEmpty())
      value = match.captured(5);
    if (value.isEmpty())
      value = match.captured(2);
    parameter.expression = fromFoam(value);
    if (!Expression::parse(parameter.expression).isValid()) {
      if (problems)
        problems->append(line);
      continue;
    }
    const QRegularExpressionMatch comment = unitAndComment.match(match.captured(7));
    parameter.unit = comment.captured(3).trimmed();
    parameter.comment = comment.captured(4).trimmed();
    parameters.append(parameter);
  }
  return parameters;
}

QStringList adopt(CaseSetup &setup, const QVector<Parameter> &fromFile) {
  QStringList changes;
  for (const Parameter &read : fromFile) {
    Parameter *existing = nullptr;
    for (Parameter &parameter : setup.parameters) {
      if (parameter.name == read.name)
        existing = &parameter;
    }
    if (!existing) {
      if (!Parameters::nameProblem(setup, read.name).isEmpty())
        continue;
      setup.parameters.append(read);
      changes << QObject::tr("%1 = %2 added").arg(read.name, read.expression);
      continue;
    }
    if (!sameExpression(existing->expression, read.expression)) {
      changes << QObject::tr("%1 = %2 (was %3)").arg(read.name, read.expression, existing->expression);
      existing->expression = read.expression;
    }
    // A unit or comment left out of the file is not taken away
    if (!read.unit.isEmpty() && read.unit != existing->unit) {
      changes << QObject::tr("%1's unit %2").arg(read.name, read.unit);
      existing->unit = read.unit;
    }
    if (!read.comment.isEmpty() && read.comment != existing->comment)
      existing->comment = read.comment;
  }
  if (!changes.isEmpty())
    Parameters::resolve(setup);
  return changes;
}

} // namespace ParameterReferences

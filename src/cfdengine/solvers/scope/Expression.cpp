#include "Expression.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QVector>

#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kE = 2.71828182845904523536;

enum class Kind { Number, Name, Negate, Add, Subtract, Multiply, Divide, Power, Call };

// How a function is worked out, written, and what it does to units
enum class UnitRule { Same, Dimensionless, Root2, Root3, Square, Power };

struct Function {
  int arity;
  double (*apply)(const double *);
  // Its name in ESI's #eval, and in C++ for Foundation's #calc
  QString eval;
  QString calc;
  UnitRule units;
};

const QHash<QString, Function> &functionTable() {
  static const QHash<QString, Function> table{
      {QStringLiteral("sqrt"), {1, [](const double *a) { return std::sqrt(a[0]); }, "sqrt", "sqrt", UnitRule::Root2}},
      {QStringLiteral("cbrt"), {1, [](const double *a) { return std::cbrt(a[0]); }, "cbrt", "cbrt", UnitRule::Root3}},
      {QStringLiteral("sqr"), {1, [](const double *a) { return a[0] * a[0]; }, "sqr", "sqr", UnitRule::Square}},
      {QStringLiteral("pow"), {2, [](const double *a) { return std::pow(a[0], a[1]); }, "pow", "pow", UnitRule::Power}},
      {QStringLiteral("exp"), {1, [](const double *a) { return std::exp(a[0]); }, "exp", "exp", UnitRule::Dimensionless}},
      {QStringLiteral("log"), {1, [](const double *a) { return std::log(a[0]); }, "log", "log", UnitRule::Dimensionless}},
      {QStringLiteral("log10"), {1, [](const double *a) { return std::log10(a[0]); }, "log10", "log10", UnitRule::Dimensionless}},
      {QStringLiteral("sin"), {1, [](const double *a) { return std::sin(a[0]); }, "sin", "sin", UnitRule::Dimensionless}},
      {QStringLiteral("cos"), {1, [](const double *a) { return std::cos(a[0]); }, "cos", "cos", UnitRule::Dimensionless}},
      {QStringLiteral("tan"), {1, [](const double *a) { return std::tan(a[0]); }, "tan", "tan", UnitRule::Dimensionless}},
      {QStringLiteral("asin"), {1, [](const double *a) { return std::asin(a[0]); }, "asin", "asin", UnitRule::Dimensionless}},
      {QStringLiteral("acos"), {1, [](const double *a) { return std::acos(a[0]); }, "acos", "acos", UnitRule::Dimensionless}},
      {QStringLiteral("atan"), {1, [](const double *a) { return std::atan(a[0]); }, "atan", "atan", UnitRule::Dimensionless}},
      {QStringLiteral("atan2"), {2, [](const double *a) { return std::atan2(a[0], a[1]); }, "atan2", "atan2", UnitRule::Dimensionless}},
      {QStringLiteral("sinh"), {1, [](const double *a) { return std::sinh(a[0]); }, "sinh", "sinh", UnitRule::Dimensionless}},
      {QStringLiteral("cosh"), {1, [](const double *a) { return std::cosh(a[0]); }, "cosh", "cosh", UnitRule::Dimensionless}},
      {QStringLiteral("tanh"), {1, [](const double *a) { return std::tanh(a[0]); }, "tanh", "tanh", UnitRule::Dimensionless}},
      {QStringLiteral("abs"), {1, [](const double *a) { return std::abs(a[0]); }, "mag", "mag", UnitRule::Same}},
      {QStringLiteral("floor"), {1, [](const double *a) { return std::floor(a[0]); }, "floor", "floor", UnitRule::Same}},
      {QStringLiteral("ceil"), {1, [](const double *a) { return std::ceil(a[0]); }, "ceil", "ceil", UnitRule::Same}},
      {QStringLiteral("round"), {1, [](const double *a) { return std::round(a[0]); }, "round", "round", UnitRule::Same}},
      {QStringLiteral("min"), {2, [](const double *a) { return std::min(a[0], a[1]); }, "min", "min", UnitRule::Same}},
      {QStringLiteral("max"), {2, [](const double *a) { return std::max(a[0], a[1]); }, "max", "max", UnitRule::Same}},
  };
  return table;
}

bool isConstant(const QString &name) { return name == QLatin1String("pi") || name == QLatin1String("e"); }

struct Token {
  enum Type { Number, Name, Op, End } type;
  QString text;
  int position;
};

// Splits the text; false with error set on a character that has no place in it
bool tokenize(const QString &text, QVector<Token> *tokens, QString *error) {
  static const QRegularExpression number(QStringLiteral(R"((\d+\.?\d*|\.\d+)([eE][+-]?\d+)?)"));
  static const QRegularExpression name(QStringLiteral(R"([A-Za-z_][A-Za-z0-9_]*)"));
  int i = 0;
  while (i < text.size()) {
    const QChar c = text.at(i);
    if (c.isSpace()) {
      ++i;
      continue;
    }
    if (const auto match = number.match(text, i, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption); match.hasMatch()) {
      tokens->append({Token::Number, match.captured(), i});
      i += match.capturedLength();
      continue;
    }
    if (const auto match = name.match(text, i, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption); match.hasMatch()) {
      tokens->append({Token::Name, match.captured(), i});
      i += match.capturedLength();
      continue;
    }
    if (QStringLiteral("+-*/^(),").contains(c)) {
      tokens->append({Token::Op, QString(c), i});
      ++i;
      continue;
    }
    *error = QObject::tr("“%1” cannot be in an expression").arg(c);
    return false;
  }
  tokens->append({Token::End, QString(), int(text.size())});
  return true;
}

} // namespace

struct Expression::Node {
  Kind kind;
  double number = 0;
  QString text;
  std::vector<std::shared_ptr<const Node>> children;
};

namespace {

using NodePtr = std::shared_ptr<const Expression::Node>;

NodePtr make(Kind kind, std::vector<NodePtr> children = {}, const QString &text = {}, double number = 0) {
  auto node = std::make_shared<Expression::Node>();
  node->kind = kind;
  node->children = std::move(children);
  node->text = text;
  node->number = number;
  return node;
}

class Parser {
public:
  explicit Parser(const QVector<Token> &tokens) : m_tokens(tokens) {}

  NodePtr parse(QString *error) {
    NodePtr root = sum();
    if (root && peek().type != Token::End)
      fail(QObject::tr("“%1” is not expected here").arg(peek().text));
    if (!m_error.isEmpty()) {
      *error = m_error;
      return nullptr;
    }
    return root;
  }

private:
  const Token &peek() const { return m_tokens.at(m_at); }
  bool takeOp(const char *op) {
    if (peek().type == Token::Op && peek().text == QLatin1String(op)) {
      ++m_at;
      return true;
    }
    return false;
  }
  NodePtr fail(const QString &message) {
    if (m_error.isEmpty())
      m_error = message;
    return nullptr;
  }

  NodePtr sum() {
    NodePtr left = product();
    while (left) {
      if (takeOp("+"))
        left = binary(Kind::Add, left, product());
      else if (takeOp("-"))
        left = binary(Kind::Subtract, left, product());
      else
        break;
    }
    return left;
  }
  NodePtr product() {
    NodePtr left = unary();
    while (left) {
      if (takeOp("*"))
        left = binary(Kind::Multiply, left, unary());
      else if (takeOp("/"))
        left = binary(Kind::Divide, left, unary());
      else
        break;
    }
    return left;
  }
  NodePtr unary() {
    if (takeOp("-")) {
      NodePtr operand = unary();
      return operand ? make(Kind::Negate, {operand}) : nullptr;
    }
    if (takeOp("+"))
      return unary();
    return power();
  }
  NodePtr power() {
    NodePtr base = primary();
    if (base && takeOp("^"))
      return binary(Kind::Power, base, unary());
    return base;
  }
  NodePtr binary(Kind kind, const NodePtr &left, const NodePtr &right) {
    if (!left || !right)
      return nullptr;
    return make(kind, {left, right});
  }
  NodePtr primary() {
    const Token token = peek();
    if (token.type == Token::Number) {
      ++m_at;
      return make(Kind::Number, {}, token.text, token.text.toDouble());
    }
    if (token.type == Token::Name) {
      ++m_at;
      if (!takeOp("("))
        return make(Kind::Name, {}, token.text);
      const auto function = functionTable().constFind(token.text);
      if (function == functionTable().cend())
        return fail(QObject::tr("“%1” is not a function").arg(token.text));
      std::vector<NodePtr> arguments;
      if (!takeOp(")")) {
        do {
          NodePtr argument = sum();
          if (!argument)
            return nullptr;
          arguments.push_back(argument);
        } while (takeOp(","));
        if (!takeOp(")"))
          return fail(QObject::tr("A “)” is missing"));
      }
      if (int(arguments.size()) != function->arity)
        return fail(QObject::tr("%1 takes %n value(s)", "", function->arity).arg(token.text));
      return make(Kind::Call, arguments, token.text);
    }
    if (takeOp("(")) {
      NodePtr inner = sum();
      if (inner && !takeOp(")"))
        return fail(QObject::tr("A “)” is missing"));
      return inner;
    }
    if (token.type == Token::End)
      return fail(QObject::tr("The expression ends too soon"));
    return fail(QObject::tr("“%1” is not expected here").arg(token.text));
  }

  const QVector<Token> &m_tokens;
  int m_at = 0;
  QString m_error;
};

void collectNames(const NodePtr &node, QStringList *names) {
  if (node->kind == Kind::Name && !isConstant(node->text) && !names->contains(node->text))
    names->append(node->text);
  for (const NodePtr &child : node->children)
    collectNames(child, names);
}

std::optional<double> evaluateNode(const NodePtr &node, const std::function<std::optional<double>(const QString &)> &lookup,
                                   QString *error) {
  const auto fail = [&](const QString &message) -> std::optional<double> {
    if (error && error->isEmpty())
      *error = message;
    return std::nullopt;
  };
  switch (node->kind) {
  case Kind::Number:
    return node->number;
  case Kind::Name: {
    if (node->text == QLatin1String("pi"))
      return kPi;
    if (node->text == QLatin1String("e"))
      return kE;
    const std::optional<double> value = lookup ? lookup(node->text) : std::nullopt;
    if (!value)
      return fail(QObject::tr("There is no parameter %1").arg(node->text));
    return value;
  }
  default:
    break;
  }
  std::vector<double> values;
  for (const NodePtr &child : node->children) {
    const std::optional<double> value = evaluateNode(child, lookup, error);
    if (!value)
      return std::nullopt;
    values.push_back(*value);
  }
  switch (node->kind) {
  case Kind::Negate:
    return -values[0];
  case Kind::Add:
    return values[0] + values[1];
  case Kind::Subtract:
    return values[0] - values[1];
  case Kind::Multiply:
    return values[0] * values[1];
  case Kind::Divide:
    if (values[1] == 0)
      return fail(QObject::tr("It divides by zero"));
    return values[0] / values[1];
  case Kind::Power:
    return std::pow(values[0], values[1]);
  case Kind::Call:
    return functionTable().value(node->text).apply(values.data());
  default:
    return std::nullopt;
  }
}

// A unit, or "free" for a number written alone, which takes the unit of what it is added to
struct Inferred {
  Unit unit;
  bool free = false;
};

std::optional<double> constantValue(const NodePtr &node) {
  QStringList names;
  collectNames(node, &names);
  if (!names.isEmpty())
    return std::nullopt;
  return evaluateNode(node, {}, nullptr);
}

Inferred inferUnit(const NodePtr &node, const std::function<Unit(const QString &)> &lookup, QString *warning) {
  const auto warn = [&](const QString &message) {
    if (warning && warning->isEmpty())
      *warning = message;
  };
  // Two values combined as a sum: the same unit, or a number's
  const auto alike = [&](const Inferred &a, const Inferred &b, const QString &what) -> Inferred {
    if (a.free)
      return b;
    if (b.free)
      return a;
    if (!a.unit.isKnown() || !b.unit.isKnown())
      return {};
    if (!a.unit.sameAs(b.unit))
      warn(what);
    return a;
  };
  const auto powered = [&](const Inferred &base, const NodePtr &exponentNode) -> Inferred {
    if (base.free)
      return {Unit::dimensionless(), true};
    const std::optional<double> exponent = constantValue(exponentNode);
    if (base.unit.isDimensionless())
      return {Unit::dimensionless(), false};
    if (!exponent)
      return {};
    return {base.unit.power(*exponent), false};
  };
  switch (node->kind) {
  case Kind::Number:
    return {Unit::dimensionless(), true};
  case Kind::Name:
    if (isConstant(node->text))
      return {Unit::dimensionless(), true};
    return {lookup ? lookup(node->text) : Unit(), false};
  case Kind::Negate:
    return inferUnit(node->children[0], lookup, warning);
  default:
    break;
  }
  std::vector<Inferred> args;
  for (const NodePtr &child : node->children)
    args.push_back(inferUnit(child, lookup, warning));
  switch (node->kind) {
  case Kind::Add:
  case Kind::Subtract:
    return alike(args[0], args[1], QObject::tr("It adds values of different units"));
  case Kind::Multiply:
  case Kind::Divide: {
    if (args[0].free && args[1].free)
      return {Unit::dimensionless(), true};
    const Unit a = args[0].free ? Unit::dimensionless() : args[0].unit;
    const Unit b = args[1].free ? Unit::dimensionless() : args[1].unit;
    return {node->kind == Kind::Multiply ? a.times(b) : a.dividedBy(b), false};
  }
  case Kind::Power:
    return powered(args[0], node->children[1]);
  case Kind::Call: {
    const Function function = functionTable().value(node->text);
    switch (function.units) {
    case UnitRule::Same:
      return args.size() == 2 ? alike(args[0], args[1], QObject::tr("%1 compares values of different units").arg(node->text)) : args[0];
    case UnitRule::Root2:
      return args[0].free ? args[0] : Inferred{args[0].unit.power(0.5), false};
    case UnitRule::Root3:
      return args[0].free ? args[0] : Inferred{args[0].unit.power(1.0 / 3), false};
    case UnitRule::Square:
      return args[0].free ? args[0] : Inferred{args[0].unit.power(2), false};
    case UnitRule::Power:
      return powered(args[0], node->children[1]);
    case UnitRule::Dimensionless:
      for (const Inferred &arg : args) {
        if (!arg.free && arg.unit.isKnown() && !arg.unit.isDimensionless())
          warn(QObject::tr("%1 is of a value with units").arg(node->text));
      }
      return {Unit::dimensionless(), false};
    }
    return {};
  }
  default:
    return {};
  }
}

// Binding strength, for parentheses where they are needed
int precedence(const NodePtr &node) {
  switch (node->kind) {
  case Kind::Add:
  case Kind::Subtract:
    return 1;
  case Kind::Multiply:
  case Kind::Divide:
    return 2;
  case Kind::Negate:
    return 3;
  default:
    // A number written with a sign is one value; a power is written as pow()
    return node->kind == Kind::Number && node->text.startsWith(QLatin1Char('-')) ? 3 : 5;
  }
}

QString writeNode(const NodePtr &node, Expression::Syntax syntax) {
  const bool calc = syntax == Expression::Syntax::Calc;
  const auto wrapped = [&](const NodePtr &child, int needed) {
    const QString text = writeNode(child, syntax);
    return precedence(child) < needed ? QLatin1Char('(') + text + QLatin1Char(')') : text;
  };
  switch (node->kind) {
  case Kind::Number: {
    QString text = node->text;
    // C++ reads 1/2 as 0; 1.0/2 is a half
    if (calc && !text.contains(QLatin1Char('.')) && !text.contains(QLatin1Char('e')) && !text.contains(QLatin1Char('E')))
      text += QStringLiteral(".0");
    return text;
  }
  case Kind::Name:
    if (node->text == QLatin1String("pi"))
      return calc ? QStringLiteral("3.14159265358979") : QStringLiteral("pi()");
    if (node->text == QLatin1String("e"))
      return QStringLiteral("2.71828182845905");
    return calc ? QStringLiteral("scalar($%1)").arg(node->text) : QStringLiteral("$") + node->text;
  case Kind::Negate:
    return QLatin1Char('-') + wrapped(node->children[0], 3);
  case Kind::Add:
    return wrapped(node->children[0], 1) + QLatin1Char('+') + wrapped(node->children[1], 2);
  case Kind::Subtract:
    return wrapped(node->children[0], 1) + QLatin1Char('-') + wrapped(node->children[1], 2);
  case Kind::Multiply:
    return wrapped(node->children[0], 2) + QLatin1Char('*') + wrapped(node->children[1], 3);
  case Kind::Divide:
    return wrapped(node->children[0], 2) + QLatin1Char('/') + wrapped(node->children[1], 3);
  case Kind::Power:
    return QStringLiteral("pow(%1, %2)").arg(writeNode(node->children[0], syntax), writeNode(node->children[1], syntax));
  case Kind::Call: {
    const Function function = functionTable().value(node->text);
    QStringList arguments;
    for (const NodePtr &child : node->children)
      arguments << writeNode(child, syntax);
    return (calc ? function.calc : function.eval) + QLatin1Char('(') + arguments.join(QStringLiteral(", ")) + QLatin1Char(')');
  }
  }
  return {};
}

} // namespace

Expression Expression::parse(const QString &text) {
  Expression expression;
  expression.m_text = text.trimmed();
  QVector<Token> tokens;
  if (expression.m_text.isEmpty()) {
    expression.m_error = QObject::tr("The expression is empty");
    return expression;
  }
  if (!tokenize(expression.m_text, &tokens, &expression.m_error))
    return expression;
  Parser parser(tokens);
  expression.m_root = parser.parse(&expression.m_error);
  return expression;
}

bool Expression::isNumber() const {
  if (!m_root)
    return false;
  const NodePtr &node = m_root->kind == Kind::Negate ? m_root->children[0] : m_root;
  return node->kind == Kind::Number;
}

bool Expression::isName() const { return m_root && m_root->kind == Kind::Name && !isConstant(m_root->text); }

QStringList Expression::names() const {
  QStringList list;
  if (m_root)
    collectNames(m_root, &list);
  return list;
}

std::optional<double> Expression::evaluate(const std::function<std::optional<double>(const QString &)> &lookup,
                                           QString *error) const {
  if (!m_root) {
    if (error)
      *error = m_error;
    return std::nullopt;
  }
  QString message;
  const std::optional<double> value = evaluateNode(m_root, lookup, &message);
  if (value && !std::isfinite(*value))
    message = QObject::tr("The result is not a number");
  if (!message.isEmpty()) {
    if (error)
      *error = message;
    return std::nullopt;
  }
  return value;
}

Unit Expression::unit(const std::function<Unit(const QString &)> &lookup, QString *warning) const {
  if (!m_root)
    return {};
  const Inferred inferred = inferUnit(m_root, lookup, warning);
  // A number alone has no unit of its own
  return inferred.free ? Unit() : inferred.unit;
}

QString Expression::foam(Syntax syntax) const { return m_root ? writeNode(m_root, syntax) : QString(); }

QString Expression::renamed(const QString &text, const QString &from, const QString &to) {
  QVector<Token> tokens;
  QString error;
  if (!tokenize(text, &tokens, &error))
    return text;
  QString result = text;
  // From the end, so earlier positions stay where they are
  for (int i = tokens.size() - 1; i >= 0; --i) {
    const Token &token = tokens.at(i);
    const bool call = i + 1 < tokens.size() && tokens.at(i + 1).type == Token::Op && tokens.at(i + 1).text == QLatin1String("(");
    if (token.type == Token::Name && token.text == from && !call)
      result.replace(token.position, token.text.size(), to);
  }
  return result;
}

bool Expression::isParameterName(const QString &name) {
  static const QRegularExpression word(QStringLiteral(R"(^[A-Za-z_][A-Za-z0-9_]*$)"));
  return word.match(name).hasMatch() && !isConstant(name) && !functionTable().contains(name) &&
         name != QLatin1String("FoamFile");
}

QStringList Expression::functions() {
  QStringList names = functionTable().keys();
  names.sort();
  return names;
}

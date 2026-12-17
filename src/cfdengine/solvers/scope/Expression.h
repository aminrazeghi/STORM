#ifndef EXPRESSION_H
#define EXPRESSION_H

#include "Unit.h"

#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>

/**
 * Expression — a value written as arithmetic of numbers and the case's parameters,
 * such as "2*Uin", "sqrt(g*H)", or "Uin^2/2". STORM works it out itself, so every check
 * sees a number, and writes it for OpenFOAM to work out too (see ParameterReferences),
 * so the case follows a parameter edited outside STORM.
 *
 * Grammar: + - * / and ^ (power, right-associative, above unary minus: -x^2 is -(x^2)),
 * parentheses, numbers (1, 0.5, 1e-5), names (letters, digits, and _, not starting
 * with a digit), the constants pi and e, and the functions below, which ESI's #eval and
 * a C++ compiler (Foundation's #calc) both have.
 */
class Expression {
public:
  // How OpenFOAM works one out: ESI's #eval, or Foundation's #calc, which compiles C++
  enum class Syntax { Eval, Calc };

  Expression() = default;
  static Expression parse(const QString &text);

  bool isValid() const { return m_root != nullptr; }
  // What is wrong with the text, for a field to show
  QString error() const { return m_error; }
  QString text() const { return m_text; }
  // A number alone, with or without a sign: "2", "-1e-5"
  bool isNumber() const;
  // A name alone: "Uin"
  bool isName() const;
  // The names it uses, each once, in order
  QStringList names() const;

  // Its value, the names looked up; nullopt with error set for an unknown name, a
  // division by zero, or a result that is not a finite number
  std::optional<double> evaluate(const std::function<std::optional<double>(const QString &)> &lookup,
                                 QString *error = nullptr) const;
  // Its unit, from the names' units: unknown where a name's is, and with warning set
  // for adding what differs, or a function of something with dimensions
  Unit unit(const std::function<Unit(const QString &)> &lookup, QString *warning = nullptr) const;

  // As OpenFOAM writes it inside #eval "…" or #calc "…": each name as $name, which
  // OpenFOAM expands from the dictionary; for #calc, each name as scalar($name) and each
  // number with a decimal point, as C++ divides whole numbers as whole numbers
  QString foam(Syntax syntax) const;
  // The text as written, each use of the name from renamed to
  static QString renamed(const QString &text, const QString &from, const QString &to);
  // Whether a parameter can have this name: an OpenFOAM word that the grammar reads as a
  // name, and not a constant or function
  static bool isParameterName(const QString &name);
  // The functions known, for completion
  static QStringList functions();

  struct Node;

private:
  std::shared_ptr<const Node> m_root;
  QString m_text;
  QString m_error;
};

#endif // !EXPRESSION_H

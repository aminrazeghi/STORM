#ifndef PARAMETERREFERENCES_H
#define PARAMETERREFERENCES_H

#include "DictBuilder.h"
#include "scope/CaseSetup.h"
#include "ICaseLayout.h"
#include "scope/Expression.h"

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QString>
#include <QVector>

#include <functional>
#include <optional>

class ISolver;
class IForkAdapter;

/**
 * ParameterReferences — the project's parameters in the case, so that it follows a
 * parameter edited outside STORM, as OpenFOAM's own parameterised tutorials do.
 *
 * system/caseParameters holds every parameter: a number as it is, an expression as
 * ESI's #eval "…" (worked out as it is read) or the Foundation's #calc "…" (compiled,
 * which needs a compiler; ESI's shipped OpenFOAM has #eval). A file that has a setting
 * given by an expression of parameters includes it, and writes that setting as $name,
 * or as #eval or #calc of the expression.
 *
 * How the settings are found in the files without every writer knowing of parameters:
 * the case is generated a second time with each such setting given a number of its own
 * (a sentinel no setting has), and the two texts are compared word by word. Where the
 * second has a sentinel and the first the setting's number, the reference is written;
 * anywhere else, and in a file whose words do not line up, the number stays: a setting
 * a writer turns into another number (ν = μ/ρ) is written as that number.
 */
namespace ParameterReferences {

inline const QString kFile = CaseFile::caseParameters();
inline const QString kInclude = QStringLiteral("#include \"$FOAM_CASE/%1\"").arg(kFile);

Expression::Syntax syntaxFor(const IForkAdapter &adapter);

// Whether the case has anything to write of them
bool any(const CaseSetup &setup);
// system/caseParameters, each parameter after those it uses
QByteArray parametersFile(const CaseSetup &setup, Expression::Syntax syntax);
// Each file of files as text, the settings given by an expression of parameters written
// as references to them. referencing, if given, lists the files that include the parameters.
QMap<QString, QByteArray> render(const ISolver &solver, const CaseSetup &setup, const DictBuilder &files,
                                  Expression::Syntax syntax, QStringList *referencing = nullptr);

// The settings that follow a parameter, by key: those whose expression has a name in it
QMap<QString, QString> followers(const CaseSetup &setup);
// A number no setting has, one for each key, to find where each setting is written
QHash<qint64, QString> sentinels(const QStringList &keys);
// text with its settings written as references, found by comparing it with markedText, the
// same file rendered with the sentinels: changed and including the parameters, or text
// as it is when nothing of it refers to one
QByteArray withReferences(const QByteArray &text, const QByteArray &markedText, const QMap<QString, QString> &followers,
                          const QHash<qint64, QString> &sentinels, const std::function<std::optional<double>(const QString &)> &valueOf,
                          Expression::Syntax syntax);

// The parameters a caseParameters file holds, read back, expressions in STORM's syntax;
// problems lists entries that could not be read
QVector<Parameter> read(const QByteArray &text, QStringList *problems = nullptr);
// Takes into setup what the file says differently: a parameter's expression, unit, or
// comment, and parameters added; a parameter left out is kept, as settings may use it.
// Returns what changed, in words.
QStringList adopt(CaseSetup &setup, const QVector<Parameter> &fromFile);

} // namespace ParameterReferences

#endif // !PARAMETERREFERENCES_H

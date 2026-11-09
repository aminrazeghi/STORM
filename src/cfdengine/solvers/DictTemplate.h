#ifndef DICTTEMPLATE_H
#define DICTTEMPLATE_H

#include "DictBuilder.h"
#include "EffectiveCase.h"
#include "Issue.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QString>

class IForkAdapter;

/**
 * Writing the catalogs' dictionary templates: boundary conditions (bcTypes.json),
 * addons' entries (addons.json), and the values settings hold.
 *
 * A setting of type fieldValue or function1 is a number or a vector when uniform, or
 * an object: {"kind": "uniform", "value": v}, {"kind": "table", "points": [[t, v], ...]},
 * or {"kind": "csvFile" | "expression", ...}, which are not written yet.
 */
namespace DictTemplate {

// A template's variables, each as its dictionary text
using Vars = QMap<QString, QString>;

// text with each ${name} of vars replaced
QString fill(const QString &text, const Vars &vars);
// A JSON value as OpenFOAM writes it: 1e-05, (0 0 1), yes, or a word
QString foamValue(const QJsonValue &value);
// Writes entries into node: values filled in, objects as sub-dictionaries, arrays of
// objects as lists of dictionaries each named by its "_keyword", and keys starting
// with @ through the fork adapter
void render(const QJsonObject &entries, const Vars &vars, DictNode &node, const IForkAdapter &adapter);
// The dictionary at "a/b/c" below root, created if missing
DictNode &nodeAt(DictNode &root, const QString &path);

// Whether a setting varies in time, rather than being uniform
bool isVarying(const QJsonValue &value);
// The uniform value of a setting
QJsonValue uniformValue(const QJsonValue &value);
// As a field's value: "uniform (10 0 0)"
QString fieldValueText(const QJsonValue &value);
// As a Function1 of time: "10" or "table ((0 1) (1 2))"; empty, with error set, for
// what cannot be written yet
QString function1Text(const QJsonValue &value, QString *error);

// Writes one condition into its patch's entry of boundaryField
QList<Issue> renderBoundaryCondition(const EffectiveBc &bc, const QJsonObject &bcType, const IForkAdapter &adapter,
                                     DictNode &entry);

} // namespace DictTemplate

#endif // !DICTTEMPLATE_H

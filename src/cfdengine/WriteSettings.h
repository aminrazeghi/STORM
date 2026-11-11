#ifndef WRITESETTINGS_H
#define WRITESETTINGS_H

#include <QJsonValue>
#include <QList>
#include <QPair>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class ValueStore;

// How the project's files are written: controlDict's write and time-name entries, the
// same for meshing and for the solver. Saved as case/write/<entry> in the physics'
// values; an unset one is its default.
namespace WriteSettings {

struct Setting {
  QString key;
  QString label;
  // "enum", "integer", or "bool", as ParameterField draws them
  QString type;
  QJsonValue fallback;
  QStringList choices;
  int minimum = 0;
  int maximum = 0;
  QString description;
};

const QList<Setting> &all();
QString path(const QString &key);

using Lookup = std::function<QJsonValue(const QString &path)>;
Lookup lookupIn(const ValueStore &values);

// A setting's value, its default where unset or not one it can take
QJsonValue value(const Lookup &lookup, const QString &key);
// Each entry as controlDict has it, in order: {"writeFormat", "binary"}, ...
QList<QPair<QString, QString>> entries(const Lookup &lookup);
// controlDict's lines for them, keys padded as OpenFOAM's own files have them
QString controlDictLines(const Lookup &lookup);
// ParameterField specs, each with its value and path
QVariantList view(const Lookup &lookup);
// Stores the known settings of {key: value}, a new project's choices
void apply(ValueStore &values, const QVariantMap &settings);

} // namespace WriteSettings

#endif // WRITESETTINGS_H

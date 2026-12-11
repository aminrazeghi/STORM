#ifndef CATALOG_H
#define CATALOG_H

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * Catalog — what STORM knows about physics as data, from the JSON files in
 * :/storm/solvers/catalog/: modules (their options and fields), fields (with the
 * conditions each patch role may take), boundary-condition types, patch presets,
 * addons, materials (the kinds, and the database of fluids and solids each kind's
 * starter materials come from), and the selector schema. Each file is checked against its schema
 * when loaded, and the files against each other (a field a module names must exist,
 * and so on); errors() lists everything wrong. It holds no case state: one instance
 * serves every case.
 *
 * Entries are returned as their JSON, as the files describe them; an unknown id gives
 * an empty object.
 */
class Catalog {
public:
  // The bundled files
  Catalog();
  // The bundled files, with these replacing the bundled file of the same name, such as
  // "modules.json"; for tests
  explicit Catalog(const QMap<QString, QByteArray> &replacements);

  // Loaded once and shared
  static const Catalog &bundled();
  // The names of the catalog's files, data and schemas
  static QStringList fileNames();

  QStringList errors() const { return m_errors; }
  // Every "_todo" note, as "<file>: <path>: <note>"
  QStringList todos() const { return m_todos; }

  QJsonObject module(const QString &id) const { return m_modules.value(id).toObject(); }
  QStringList moduleIds() const { return m_modules.keys(); }
  QJsonObject pairOption(const QString &id) const { return m_pairOptions.value(id).toObject(); }
  QJsonObject step(const QString &id) const { return m_steps.value(id).toObject(); }
  // The settings of a collection's items, which a blueprint names by itemSchemaRef
  QJsonArray itemSchema(const QString &id) const { return m_itemSchemas.value(id).toArray(); }
  QStringList stepIds() const { return m_steps.keys(); }

  QJsonObject field(const QString &id) const { return m_fields.value(id).toObject(); }
  QStringList fieldIds() const { return m_fields.keys(); }
  // The id of the field whose name (or name template) is exactly this, or empty
  QString fieldIdByName(const QString &name) const;

  QJsonObject bcType(const QString &name) const { return m_bcTypes.value(name).toObject(); }
  QStringList bcTypeNames() const { return m_bcTypes.keys(); }

  QJsonObject preset(const QString &id) const { return m_presets.value(id).toObject(); }
  QStringList presetIds() const { return m_presets.keys(); }

  QJsonObject addon(const QString &id) const { return m_addons.value(id).toObject(); }
  // numerics.json: the Numerics tab's choices (schemes, linearSolvers, algorithms)
  QJsonObject numerics() const { return m_numerics; }
  QStringList addonIds() const { return m_addons.keys(); }

  QJsonObject materialKind(const QString &kind) const { return m_materialKinds.value(kind).toObject(); }
  // A starter material of this kind, or empty: the database's (fluids.json, solids.json)
  // as that kind, with its properties, and its category, temperature (T), colour, note,
  // and source where it has them
  QJsonObject material(const QString &name, const QString &kind) const;
  QStringList materialNames(const QString &kind) const;

  // Why a selector is not one, or empty
  QStringList selectorErrors(const QJsonValue &selector) const;

private:
  void load(const QMap<QString, QByteArray> &replacements);
  void crossCheck();

  QStringList m_errors;
  QStringList m_todos;
  QJsonObject m_modules;
  QJsonObject m_pairOptions;
  QJsonObject m_steps;
  QJsonObject m_itemSchemas;
  QJsonObject m_fields;
  QJsonObject m_bcTypes;
  QJsonObject m_presets;
  QJsonObject m_addons;
  QJsonObject m_numerics;
  QJsonObject m_materialKinds;
  QVector<QJsonObject> m_materials;
  QMap<QString, QJsonObject> m_schemas;
};

#endif // !CATALOG_H

#include "SolverCases.h"

#include "cfdengine/solvers/JsonSchema.h"
#include "cfdengine/solvers/SolverRegistry.h"
#include "cfdengine/solvers/catalog/Catalog.h"
#include "cfdengine/solvers/modules/CompressibleFlowModule.h"

#include <QJsonArray>

#include <QDir>
#include <QJsonDocument>

#include <gtest/gtest.h>

using namespace cases;

namespace {

QJsonObject sourceJson(const QString &relative) {
  return QJsonDocument::fromJson(readFile(QStringLiteral(STORM_SOLVERS_DIR "/") + relative)).object();
}

// The schemas of the catalog, by file name, for cross-file references
QMap<QString, QJsonObject> catalogSchemas() {
  QMap<QString, QJsonObject> schemas;
  for (const QString &name : Catalog::fileNames()) {
    if (name.endsWith(QLatin1String(".schema.json")))
      schemas.insert(name, sourceJson(QStringLiteral("catalog/") + name));
  }
  return schemas;
}

} // namespace

TEST(CatalogTest, EveryFileMatchesItsSchema) {
  // solvers.json, from the source tree
  const QStringList solverErrors = JsonSchema(sourceJson("solvers.schema.json")).errors(sourceJson("solvers.json"));
  EXPECT_TRUE(solverErrors.isEmpty()) << solverErrors.join('\n').toStdString();
  // Each catalog against its own, which refer to common.schema.json
  const QMap<QString, QJsonObject> schemas = catalogSchemas();
  for (const QString &name : {"modules", "fields", "bcTypes", "bcPresets", "addons", "materials"}) {
    const QString file = QStringLiteral("catalog/%1.json").arg(name);
    const QJsonObject data = sourceJson(file);
    ASSERT_FALSE(data.isEmpty()) << file.toStdString();
    const QStringList errors = JsonSchema(schemas.value(QStringLiteral("%1.schema.json").arg(name)), schemas).errors(data);
    EXPECT_TRUE(errors.isEmpty()) << file.toStdString() << ":\n" << errors.join('\n').toStdString();
  }
}

TEST(CatalogTest, TheRegistryAndCatalogLoadWithoutErrors) {
  const Catalog &catalog = Catalog::bundled();
  EXPECT_TRUE(catalog.errors().isEmpty()) << catalog.errors().join('\n').toStdString();
  SolverRegistry registry;
  EXPECT_TRUE(registry.errors().isEmpty()) << registry.errors().join('\n').toStdString();
  EXPECT_EQ(registry.definitions().size(), 18);
  // What is not verified is listed, not hidden
  EXPECT_FALSE(catalog.todos().isEmpty());
  EXPECT_FALSE(registry.todos().isEmpty());
  EXPECT_EQ(catalog.materialNames("solid"), (QStringList{"Aluminium", "Copper", "Steel"}));
  EXPECT_EQ(catalog.material("Water", "incompressibleFluid").value("properties").toObject().value("rho").toDouble(), 1000);
}

TEST(CatalogTest, TheSchemaCheckCatchesWhatIsWrong) {
  QJsonObject broken = sourceJson("solvers.json");
  QJsonArray solvers = broken["solvers"].toArray();
  QJsonObject first = solvers[0].toObject();
  first["family"] = "magic";
  first.remove("tier");
  solvers[0] = first;
  broken["solvers"] = solvers;
  EXPECT_EQ(JsonSchema(sourceJson("solvers.schema.json")).errors(broken).size(), 2);

  // A selector that is not one
  const Catalog &catalog = Catalog::bundled();
  EXPECT_TRUE(catalog.selectorErrors(QJsonObject{{"type", "box"}, {"min", QJsonArray{0, 0, 0}}, {"max", QJsonArray{1, 1, 1}}}).isEmpty());
  EXPECT_FALSE(catalog.selectorErrors(QJsonObject{{"type", "box"}, {"min", QJsonArray{0, 0}}}).isEmpty());
  EXPECT_FALSE(catalog.selectorErrors(QJsonObject{{"type", "torus"}}).isEmpty());
}

TEST(CatalogTest, FilesAreCheckedAgainstEachOther) {
  // A module naming a field that does not exist, and a default no role allows
  QJsonObject modules = sourceJson("catalog/modules.json");
  QJsonObject declared = modules["modules"].toObject();
  QJsonObject gravity = declared["gravity"].toObject();
  gravity["fields"] = QJsonArray{"p_rgh", "warp"};
  declared["gravity"] = gravity;
  modules["modules"] = declared;
  QJsonObject fields = sourceJson("catalog/fields.json");
  QJsonObject all = fields["fields"].toObject();
  QJsonObject k = all["k"].toObject();
  QJsonObject byRole = k["bcByRole"].toObject();
  QJsonObject wall = byRole["wall"].toObject();
  wall["default"] = "noSlip";
  byRole["wall"] = wall;
  k["bcByRole"] = byRole;
  all["k"] = k;
  fields["fields"] = all;
  const Catalog catalog({{"modules.json", QJsonDocument(modules).toJson()}, {"fields.json", QJsonDocument(fields).toJson()}});
  const QString errors = catalog.errors().join('\n');
  EXPECT_TRUE(errors.contains("unknown field \"warp\"")) << errors.toStdString();
  EXPECT_TRUE(errors.contains("the default noSlip is not allowed")) << errors.toStdString();
}

// The material properties each density reads: modules.json lists them for the Physics
// panel, and CompressibleFlowModule writes them; the two must agree, and every one is a
// property of a thermoFluid material
TEST(CatalogTest, EachDensityReadsThePropertiesItsModuleWrites) {
  SolverRegistry registry;
  const Catalog &catalog = registry.catalog();
  QStringList kindKeys;
  for (const QJsonValue &property : catalog.materialKind("thermoFluid").value("properties").toArray())
    kindKeys << property.toObject().value("key").toString();
  const QJsonArray options = catalog.module("compressibleFlow").value("options").toArray();
  ASSERT_EQ(options.size(), 1);
  const QJsonArray values = options.first().toObject().value("enum").toArray();
  ASSERT_EQ(values.size(), 3); // perfect gas, Boussinesq, constant density
  for (const QJsonValue &value : values) {
    const QString eos = value.toObject().value("value").toString();
    QStringList listed;
    for (const QJsonValue &key : value.toObject().value("materialProperties").toArray())
      listed << key.toString();
    EXPECT_EQ(listed, CompressibleFlowModule::materialProperties(eos)) << eos.toStdString();
    for (const QString &key : listed)
      EXPECT_TRUE(kindKeys.contains(key)) << key.toStdString();
  }
}

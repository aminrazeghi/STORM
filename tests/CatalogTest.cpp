#include "SolverCases.h"

#include "cfdengine/solvers/JsonSchema.h"
#include "cfdengine/solvers/SolverRegistry.h"
#include "cfdengine/solvers/catalog/Catalog.h"
#include "cfdengine/solvers/modules/CompressibleFlowModule.h"

#include <QJsonArray>

#include <QDir>
#include <QJsonDocument>

#include <gtest/gtest.h>

#include <cmath>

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
  for (const QString &name : {"modules", "fields", "bcTypes", "bcPresets", "addons", "materials", "fluids", "solids"}) {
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
  for (const char *solid : {"Aluminium", "Copper", "Steel", "Stainless steel 316", "Tool steel H13", "PTFE"})
    EXPECT_TRUE(catalog.materialNames("solid").contains(solid)) << solid;
  EXPECT_EQ(catalog.material("Water", "incompressibleFluid").value("properties").toObject().value("rho").toDouble(), 1000);
}

// The database's fluids are starter materials of each kind they have the properties for:
// a tutorial's values where given ("as"), else derived; a melt with its rheology
TEST(CatalogTest, TheDatabaseGivesEachKindItsMaterials) {
  const Catalog &catalog = Catalog::bundled();
  const QJsonObject water = catalog.material("Water", "thermoFluid").value("properties").toObject();
  EXPECT_DOUBLE_EQ(water.value("rho0").toDouble(), 998.2);
  EXPECT_DOUBLE_EQ(water.value("Pr").toDouble(), 7.01);
  EXPECT_DOUBLE_EQ(catalog.material("Air", "incompressibleFluid").value("properties").toObject().value("rho").toDouble(), 1);

  const QJsonObject ldpe = catalog.material("LDPE", "incompressibleFluid");
  EXPECT_EQ(ldpe.value("category").toString(), "polymerMelt");
  EXPECT_DOUBLE_EQ(ldpe.value("T").toDouble(), 463.15);
  const QJsonObject melt = ldpe.value("properties").toObject();
  EXPECT_DOUBLE_EQ(melt.value("nu").toDouble(), 6000.0 / 760);
  EXPECT_DOUBLE_EQ(melt.value("n").toDouble(), 0.4);
  EXPECT_DOUBLE_EQ(melt.value("etaMax").toDouble(), 6000);
  // Its heat transfer: Pr from mu, Cp, and kappa
  const QJsonObject hot = catalog.material("LDPE", "thermoFluid").value("properties").toObject();
  EXPECT_NEAR(hot.value("Pr").toDouble(), 6000.0 * 2600 / 0.24, 1);
  // Every polymer melt's power law meets its Bird-Carreau high-shear asymptote
  for (const QString &name : catalog.materialNames("incompressibleFluid")) {
    const QJsonObject material = catalog.material(name, "incompressibleFluid");
    if (material.value("category").toString() != QLatin1String("polymerMelt"))
      continue;
    const QJsonObject p = material.value("properties").toObject();
    EXPECT_NEAR(p.value("K").toDouble(), p.value("eta0").toDouble() * std::pow(p.value("lambda").toDouble(), p.value("n").toDouble() - 1),
                1e-3 * p.value("K").toDouble())
        << name.toStdString();
  }
  // Solids are solids only
  EXPECT_TRUE(catalog.material("Copper", "incompressibleFluid").isEmpty());
  EXPECT_DOUBLE_EQ(catalog.material("Stainless steel 316", "solid").value("properties").toObject().value("kappa").toDouble(), 13.4);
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

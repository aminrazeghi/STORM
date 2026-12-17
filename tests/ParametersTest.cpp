#include "FakeFoamInstall.h"
#include "SolverCases.h"

#include "cfdengine/CaseWriter.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/solvers/ParameterReferences.h"
#include "cfdengine/solvers/SolverRegistry.h"
#include "cfdengine/solvers/scope/Expression.h"
#include "cfdengine/solvers/scope/Parameters.h"
#include "cfdengine/solvers/scope/Unit.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QProcess>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include <cmath>

using namespace cases;

namespace {

std::optional<double> lookupIn(const QHash<QString, double> &values, const QString &name) {
  return values.contains(name) ? std::optional<double>(values.value(name)) : std::nullopt;
}

double eval(const QString &text, const QHash<QString, double> &values = {}) {
  QString error;
  const auto value = Expression::parse(text).evaluate([&](const QString &name) { return lookupIn(values, name); }, &error);
  EXPECT_TRUE(value.has_value()) << text.toStdString() << ": " << error.toStdString();
  return value.value_or(NAN);
}

Parameter parameter(const QString &name, const QString &expression, const QString &unit = {}) {
  Parameter p;
  p.name = name;
  p.expression = expression;
  p.unit = unit;
  return p;
}

} // namespace

TEST(UnitTest, UnitsAreReadAsTheCatalogsWriteThem) {
  EXPECT_TRUE(Unit::parse("m/s").sameAs(Unit::parse("m s⁻¹")));
  EXPECT_TRUE(Unit::parse("Pa").sameAs(Unit::parse("N/m²")));
  EXPECT_TRUE(Unit::parse("W/m²/K").sameAs(Unit::parse("kg s^-3 K^-1")));
  EXPECT_TRUE(Unit::parse("m²/s²").sameAs(Unit::parse("J/kg")));
  EXPECT_TRUE(Unit::parse("Pa s").sameAs(Unit::parse("kg/m/s")));
  EXPECT_TRUE(Unit::parse("1/s").sameAs(Unit::parse("Hz")));
  EXPECT_TRUE(Unit::parse("-").isDimensionless());
  // Same dimensions, another factor: not the same unit
  EXPECT_TRUE(Unit::parse("mm").sameDimensionsAs(Unit::parse("m")));
  EXPECT_FALSE(Unit::parse("mm").sameAs(Unit::parse("m")));
  EXPECT_FALSE(Unit::parse("°C").sameAs(Unit::parse("K")));
  EXPECT_FALSE(Unit::parse("g/mol").sameAs(Unit::parse("kg/mol")));
  // What cannot be read is not checked
  for (const char *unknown : {"", "time steps", "cells", "Pa sⁿ", "furlongs"})
    EXPECT_FALSE(Unit::parse(unknown).isKnown()) << unknown;
}

TEST(ExpressionTest, ArithmeticFollowsTheUsualRules) {
  EXPECT_DOUBLE_EQ(eval("1 + 2*3"), 7);
  EXPECT_DOUBLE_EQ(eval("(1 + 2)*3"), 9);
  EXPECT_DOUBLE_EQ(eval("2^3^2"), 512);
  EXPECT_DOUBLE_EQ(eval("-2^2"), -4);
  EXPECT_DOUBLE_EQ(eval("8/4/2"), 1);
  EXPECT_DOUBLE_EQ(eval("1e-3*2"), 0.002);
  EXPECT_DOUBLE_EQ(eval(".5 + 1."), 1.5);
  EXPECT_DOUBLE_EQ(eval("sqrt(9.81*H)", {{"H", 0.1}}), std::sqrt(0.981));
  EXPECT_DOUBLE_EQ(eval("max(a, b) - min(a, b)", {{"a", 2}, {"b", 5}}), 3);
  EXPECT_DOUBLE_EQ(eval("abs(-3) + pow(2, 10) + sqr(3) + cbrt(27)"), 3 + 1024 + 9 + 3);
  EXPECT_NEAR(eval("sin(pi/2) + cos(0) + atan2(1, 1)*4/pi"), 3, 1e-12);
  EXPECT_NEAR(eval("log(e)"), 1, 1e-12);
  EXPECT_DOUBLE_EQ(eval("floor(2.7) + ceil(2.2) + round(2.5)"), 2 + 3 + 3);
}

TEST(ExpressionTest, MistakesAreReportedNotWorkedOut) {
  for (const char *bad : {"", "2 +", "(1", "1)", "2 $ 3", "foo(1)", "sqrt(1, 2)", "2 3"})
    EXPECT_FALSE(Expression::parse(bad).isValid()) << bad;
  QString error;
  EXPECT_FALSE(Expression::parse("1/0").evaluate({}, &error));
  EXPECT_FALSE(error.isEmpty());
  error.clear();
  EXPECT_FALSE(Expression::parse("sqrt(-1)").evaluate({}, &error));
  EXPECT_FALSE(error.isEmpty());
  error.clear();
  EXPECT_FALSE(Expression::parse("Uin*2").evaluate([](const QString &) { return std::nullopt; }, &error));
  EXPECT_TRUE(error.contains("Uin")) << error.toStdString();
}

TEST(ExpressionTest, NamesAreFoundAndRenamedAsNamesOnly) {
  const Expression expression = Expression::parse("2*Uin + sqrt(H*g) - pi");
  EXPECT_EQ(expression.names(), (QStringList{"Uin", "H", "g"}));
  EXPECT_TRUE(Expression::parse("Uin").isName());
  EXPECT_FALSE(Expression::parse("pi").isName());
  EXPECT_TRUE(Expression::parse("-2.5e3").isNumber());
  // A name inside another, and a function of that name, stay
  EXPECT_EQ(Expression::renamed("U*Uin + U", "U", "V"), "V*Uin + V");
  EXPECT_EQ(Expression::renamed("max(max, 1)", "max", "top"), "max(top, 1)");
  EXPECT_TRUE(Expression::isParameterName("Uin_2"));
  for (const char *bad : {"2U", "pi", "sqrt", "a-b", "", "FoamFile"})
    EXPECT_FALSE(Expression::isParameterName(bad)) << bad;
}

// As OpenFOAM works it out: ESI's #eval reads $name; Foundation's #calc is C++, where
// 1/2 is 0, so every number and name is a double
TEST(ExpressionTest, ItIsWrittenForEachForksDirective) {
  const Expression expression = Expression::parse("1/2*Uin^2 + pi - abs(-H)");
  EXPECT_EQ(expression.foam(Expression::Syntax::Eval), "1/2*pow($Uin, 2)+pi()-mag(-$H)");
  EXPECT_EQ(expression.foam(Expression::Syntax::Calc), "1.0/2.0*pow(scalar($Uin), 2.0)+3.14159265358979-mag(-scalar($H))");
  EXPECT_EQ(Expression::parse("a-(b-c)").foam(Expression::Syntax::Eval), "$a-($b-$c)");
  EXPECT_EQ(Expression::parse("a/(b*c)").foam(Expression::Syntax::Eval), "$a/($b*$c)");
  EXPECT_EQ(Expression::parse("-(a+b)").foam(Expression::Syntax::Eval), "-($a+$b)");
}

TEST(ExpressionTest, UnitsFollowTheArithmetic) {
  const QHash<QString, Unit> units{{"U", Unit::parse("m/s")}, {"L", Unit::parse("m")}, {"nu", Unit::parse("m²/s")},
                                   {"t", Unit::parse("s")}, {"n", Unit()}};
  const auto unitOf = [&](const QString &text, QString *warning = nullptr) {
    return Expression::parse(text).unit([&](const QString &name) { return units.value(name); }, warning);
  };
  EXPECT_TRUE(unitOf("U*L/nu").isDimensionless());
  EXPECT_TRUE(unitOf("2*U").sameAs(Unit::parse("m/s")));
  EXPECT_TRUE(unitOf("L/t + U").sameAs(Unit::parse("m/s")));
  EXPECT_TRUE(unitOf("sqrt(U*U)").sameAs(Unit::parse("m/s")));
  EXPECT_TRUE(unitOf("U^2").sameAs(Unit::parse("m²/s²")));
  // A number alone has none; a name without a unit makes the whole unknown
  EXPECT_FALSE(unitOf("2").isKnown());
  EXPECT_FALSE(unitOf("n*U").isKnown());
  QString warning;
  unitOf("U + L", &warning);
  EXPECT_FALSE(warning.isEmpty());
  warning.clear();
  unitOf("sin(L)", &warning);
  EXPECT_FALSE(warning.isEmpty());
}

TEST(ParametersTest, ParametersUseEachOtherInAnyOrderButNotThemselves) {
  const Parameters::Table table({parameter("Re", "Uin*D/nu"), parameter("Uin", "2*Uref"), parameter("Uref", "5"),
                                 parameter("D", "0.1"), parameter("nu", "1e-5"), parameter("a", "b + 1"),
                                 parameter("b", "c"), parameter("c", "a"), parameter("d", "a + 1"), parameter("bad", "2 +"),
                                 parameter("missing", "nothing*2")});
  EXPECT_DOUBLE_EQ(*table.value("Re"), 10 * 0.1 / 1e-5);
  // Each after what it uses
  const QStringList order = table.order();
  EXPECT_LT(order.indexOf("Uref"), order.indexOf("Uin"));
  EXPECT_LT(order.indexOf("Uin"), order.indexOf("Re"));
  for (const char *name : {"a", "b", "c", "d", "bad", "missing"}) {
    EXPECT_FALSE(table.value(name).has_value()) << name;
    EXPECT_FALSE(table.error(name).isEmpty()) << name;
  }
  EXPECT_TRUE(table.error("a").contains("Uses itself")) << table.error("a").toStdString();
  EXPECT_TRUE(table.error("missing").contains("nothing"));
  // A unit given that the expression does not come to
  const Parameters::Table units({parameter("U", "2", "m/s"), parameter("L", "1", "m"), parameter("Q", "U*L", "m³/s")});
  EXPECT_FALSE(units.unitWarning("Q").isEmpty());
  EXPECT_TRUE(units.unitWarning("U").isEmpty());
}

TEST(ParametersTest, ASettingKeepsItsExpressionWhileItsNumberStays) {
  ValueStore store;
  const QString path = "regions/fluid/patches/inlet/U/value";
  store.set(path, QJsonArray{10, 0, 0});
  store.setExpression(ValueStore::expressionKey(path, "0"), "Uin");
  store.setExpression(ValueStore::expressionKey(path, "2"), "-W");
  // z changes, x stays: x's expression stays, z's goes
  store.set(path, QJsonArray{10, 0, 3});
  EXPECT_EQ(store.expression(path + "#0"), "Uin");
  EXPECT_TRUE(store.expression(path + "#2").isEmpty());
  // The number at a pointer, set and read
  store.setNumber(path + "#0", 12);
  EXPECT_EQ(store.value(path).toArray().at(0).toDouble(), 12);
  const QJsonValue field = ValueStore::withNumberAt(QJsonObject{{"kind", "uniform"}, {"value", QJsonArray{1, 2, 3}}}, "value/1", 7);
  EXPECT_EQ(ValueStore::numberAt(field, "value/1").toDouble(), 7);
  // Renaming and removing a patch carry and drop its expressions
  store.renameWithin("regions/fluid/patches/inlet", "regions/fluid/patches/intake");
  EXPECT_EQ(store.expression("regions/fluid/patches/intake/U/value#0"), "Uin");
  store.removeWithin("regions/fluid/patches/intake");
  EXPECT_TRUE(store.expressions().isEmpty());
}

TEST(ParametersTest, TheProjectKeepsParametersAndExpressions) {
  CaseSetup setup = pitzDaily();
  Parameter uin = parameter("Uin", "10", "m/s");
  uin.comment = "Inlet speed";
  uin.key = true;
  setup.parameters = {uin, parameter("k0", "1.5*(Uin*0.05)^2", "m²/s²")};
  setup.values.set("regions/fluid/patches/inlet/U/value", QJsonArray{1, 0, 0});
  setup.values.setExpression("regions/fluid/patches/inlet/U/value#0", "Uin");
  setup.values.set("regions/fluid/patches/inlet/k/value", 0.1);
  setup.values.setExpression("regions/fluid/patches/inlet/k/value", "k0");
  Parameters::resolve(setup);
  EXPECT_EQ(setup.values.value("regions/fluid/patches/inlet/U/value").toArray().at(0).toDouble(), 10);
  EXPECT_NEAR(setup.values.value("regions/fluid/patches/inlet/k/value").toDouble(), 0.375, 1e-12);
  EXPECT_TRUE(Parameters::problems(setup).isEmpty());

  const CaseSetup reopened = CaseSetup::fromJson(setup.toJson());
  EXPECT_EQ(reopened, setup);
  EXPECT_TRUE(reopened.parameters.first().key);

  // Renaming a parameter renames its uses
  CaseSetup renamed = setup;
  ASSERT_TRUE(Parameters::rename(renamed, "Uin", "Uinlet"));
  EXPECT_EQ(renamed.parameters[1].expression, "1.5*(Uinlet*0.05)^2");
  EXPECT_EQ(renamed.values.expression("regions/fluid/patches/inlet/U/value#0"), "Uinlet");
  EXPECT_EQ(Parameters::usersOf(renamed, "Uinlet"), (QStringList{"parameter:k0", "regions/fluid/patches/inlet/U/value#0"}));
  QString error;
  EXPECT_FALSE(Parameters::rename(renamed, "k0", "Uinlet", &error));
  EXPECT_FALSE(Parameters::rename(renamed, "k0", "endTime", &error));

  // An expression without a value is an error, so nothing stale is written
  CaseSetup broken = setup;
  broken.values.setExpression("regions/fluid/patches/inlet/k/value", "k1");
  EXPECT_TRUE(hasErrors(Parameters::problems(broken)));
  SolverRegistry registry;
  EXPECT_TRUE(hasErrors(registry.createSolver("simpleFoam", *esi())->interpret(broken).issues));

  // Units: the setting's against the expression's
  const QList<Issue> units = Parameters::unitWarnings(setup, {{"regions/fluid/patches/inlet/U/value", "m/s"},
                                                              {"regions/fluid/patches/inlet/k/value", "m/s"}});
  ASSERT_EQ(units.size(), 1);
  EXPECT_EQ(units.first().target, "regions/fluid/patches/inlet/k/value");
  EXPECT_EQ(units.first().severity, Issue::Severity::Warning);
  EXPECT_EQ(Parameters::label("regions/fluid/patches/inlet/U/value#value/1"), "fluid › inlet › U › value (y)");
}

namespace {

// pitzDaily with its inlet's speed, k, and the run's length given by parameters
CaseSetup parameterisedPitzDaily() {
  CaseSetup setup = pitzDaily();
  Parameter uin = parameter("Uin", "10", "m/s");
  uin.comment = "Inlet speed";
  setup.parameters = {uin, parameter("I", "0.05"), parameter("k0", "1.5*(Uin*I)^2", "m²/s²"), parameter("steps", "3")};
  setup.values.set("regions/fluid/patches/inlet/U/value", QJsonArray{1, 0, 0});
  setup.values.setExpression("regions/fluid/patches/inlet/U/value#0", "Uin");
  setup.values.set("regions/fluid/patches/inlet/k/value", 0.1);
  setup.values.setExpression("regions/fluid/patches/inlet/k/value", "k0");
  // An expression of its own, and a number written as a plain expression
  setup.values.set("regions/fluid/initialFields/U", QJsonArray{0, 0, 0});
  setup.values.setExpression("regions/fluid/initialFields/U#0", "Uin/2");
  setup.values.set("case/time/endTime", 1);
  setup.values.setExpression("case/time/endTime", "steps");
  setup.values.set("case/time/writeInterval", 1);
  setup.values.setExpression("case/time/writeInterval", "2+1");
  Parameters::resolve(setup);
  return setup;
}

QString textOf(const QMap<QString, QByteArray> &texts, const QString &path) { return QString::fromUtf8(texts.value(path)); }

} // namespace

TEST(ParameterReferencesTest, SettingsReferToTheParametersInEachFork) {
  const CaseSetup setup = parameterisedPitzDaily();
  for (const auto &adapter : {esi(), foundation()}) {
    SolverRegistry registry;
    const auto solver = registry.createSolver("simpleFoam", *adapter);
    DictBuilder files;
    ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(setup), files)));
    const Expression::Syntax syntax = ParameterReferences::syntaxFor(*adapter);
    EXPECT_EQ(syntax, adapter->forkKey() == "esi" ? Expression::Syntax::Eval : Expression::Syntax::Calc);
    QStringList referencing;
    const QMap<QString, QByteArray> texts = ParameterReferences::render(*solver, setup, files, syntax, &referencing);
    const QString u = textOf(texts, "0/U");
    EXPECT_TRUE(u.contains(ParameterReferences::kInclude)) << u.toStdString();
    EXPECT_TRUE(u.contains("uniform ($Uin 0 0)")) << u.toStdString();
    EXPECT_TRUE(u.contains(adapter->forkKey() == "esi" ? "uniform (#eval \"$Uin/2\" 0 0)" : "uniform (#calc \"scalar($Uin)/2.0\" 0 0)"))
        << u.toStdString();
    EXPECT_TRUE(textOf(texts, "0/k").contains("uniform $k0")) << textOf(texts, "0/k").toStdString();
    const QString controlDict = textOf(texts, "system/controlDict");
    EXPECT_TRUE(controlDict.contains(QRegularExpression("endTime +\\$steps;"))) << controlDict.toStdString();
    // A number written as an expression without names is the number
    EXPECT_TRUE(controlDict.contains(QRegularExpression("writeInterval +3;"))) << controlDict.toStdString();
    // Files without a setting of a parameter neither include them nor change
    EXPECT_FALSE(textOf(texts, "system/fvSchemes").contains("#include"));
    EXPECT_EQ(texts.value("system/fvSchemes"), renderFoamDictionary(*files.find("system/fvSchemes")));
    EXPECT_TRUE(referencing.contains("0/U") && referencing.contains("system/controlDict"));

    // The file, each parameter after those it uses
    const QString parameters = QString::fromUtf8(ParameterReferences::parametersFile(setup, syntax));
    EXPECT_LT(parameters.indexOf("\nUin "), parameters.indexOf("\nk0 ")) << parameters.toStdString();
    EXPECT_TRUE(parameters.contains("// [m/s] Inlet speed"));
    EXPECT_TRUE(parameters.contains(adapter->forkKey() == "esi" ? "#eval \"1.5*pow($Uin*$I, 2)\"" : "#calc"))
        << parameters.toStdString();

    // Read back as written: nothing to take
    CaseSetup copy = setup;
    QStringList problems;
    EXPECT_TRUE(ParameterReferences::adopt(copy, ParameterReferences::read(parameters.toUtf8(), &problems)).isEmpty());
    EXPECT_TRUE(problems.isEmpty()) << problems.join('\n').toStdString();
  }
}

// A speed written negated (refValue uniform -speed), and a setting a writer turns into
// another number, which stays a number
TEST(ParameterReferencesTest, ANegatedSettingIsAnExpressionAndATransformedOneANumber) {
  CaseSetup setup = parameterisedPitzDaily();
  setup.values.set("regions/fluid/patches/inlet/U/type", "surfaceNormalFixedValue");
  setup.values.set("regions/fluid/patches/inlet/U/speed", 1);
  setup.values.setExpression("regions/fluid/patches/inlet/U/speed", "Uin");
  Parameters::resolve(setup);
  const auto adapter = esi();
  SolverRegistry registry;
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  DictBuilder files;
  ASSERT_FALSE(hasErrors(solver->generate(solver->interpret(setup), files)));
  const QMap<QString, QByteArray> texts = ParameterReferences::render(*solver, setup, files, Expression::Syntax::Eval);
  EXPECT_TRUE(textOf(texts, "0/U").contains("refValue        uniform #eval \"-($Uin)\"")) << textOf(texts, "0/U").toStdString();
}

TEST(ParameterReferencesTest, AParameterEditedInTheFileIsTakenIn) {
  CaseSetup setup = parameterisedPitzDaily();
  const QByteArray written = ParameterReferences::parametersFile(setup, Expression::Syntax::Eval);
  QString edited = QString::fromUtf8(written);
  edited.replace(QRegularExpression("\\nUin +10;"), "\nUin             12;");
  edited.replace(QRegularExpression("\\nI +0.05;[^\\n]*"), "\nI               #eval \"0.1/2*$Uin/$Uin\"; // [-] Intensity");
  edited.replace("// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //\n",
                 "// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //\nL 0.5; // [m] Added by hand\n");
  QStringList problems;
  const QVector<Parameter> read = ParameterReferences::read(edited.toUtf8(), &problems);
  EXPECT_TRUE(problems.isEmpty()) << problems.join('\n').toStdString();
  const QStringList changes = ParameterReferences::adopt(setup, read);
  EXPECT_EQ(changes.size(), 4) << changes.join('\n').toStdString();
  EXPECT_EQ(setup.parameter("Uin")->expression, "12");
  EXPECT_EQ(setup.parameter("Uin")->comment, "Inlet speed");
  EXPECT_EQ(setup.parameter("I")->expression, "0.1/2*Uin/Uin");
  EXPECT_EQ(setup.parameter("I")->unit, "-");
  ASSERT_NE(setup.parameter("L"), nullptr);
  EXPECT_EQ(setup.parameter("L")->unit, "m");
  // The settings follow
  EXPECT_EQ(setup.values.value("regions/fluid/patches/inlet/U/value").toArray().at(0).toDouble(), 12);
  EXPECT_NEAR(setup.values.value("regions/fluid/patches/inlet/k/value").toDouble(), 1.5 * 0.6 * 0.6, 1e-12);
}

namespace {

// An entry's value as OpenFOAM reads it: ESI's foamDictionary expands what it reads, the
// Foundation's with -expand
std::string expanded(const QString &bashrc, FoamEnvironment::Variant variant, const QString &caseDir, const QString &file,
                     const QString &entry) {
  QProcess process;
  const QString expand = variant == FoamEnvironment::Variant::Foundation ? QStringLiteral("-expand ") : QString();
  process.setWorkingDirectory(caseDir);
  process.start("bash", {"-c", QStringLiteral("source '%1' >/dev/null 2>&1; foamDictionary -case '%2' %5-entry '%3' -value '%4'")
                                   .arg(bashrc, caseDir, entry, file, expand)});
  process.waitForFinished(300000);
  const QStringList lines = QString::fromUtf8(process.readAllStandardOutput()).trimmed().split('\n');
  if (process.exitCode() != 0)
    return "failed: " + QString::fromUtf8(process.readAllStandardError()).right(1500).toStdString();
  return lines.last().simplified().toStdString();
}

// pitzDaily's case with parameters, run on 2 processes, then its parameters file edited
// as a user would, which the files follow
void runParameterised(const QString &bashrc, FoamEnvironment::Variant variant, const QString &tutorial, int processors) {
  FoamEnvironment environment(bashrc);
  ASSERT_TRUE(environment.found()) << environment.error().toStdString();
  const auto adapter = IForkAdapter::create(variant, environment.version());
  SolverRegistry registry;
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  CaseSetup setup = parameterisedPitzDaily();
  setup.values.set("case/run/processors", processors);
  // Every function, written as each fork has it, worked out by OpenFOAM
  setup.parameters.append(parameter("check", "sqrt(4) + cbrt(8) + sqr(2) + pow(2, 3) + exp(0) + log(e) + log10(100) + sin(0) + "
                                             "cos(0) + tan(0) + asin(0) + acos(1) + atan(0) + atan2(0, 1) + sinh(0) + cosh(0) + "
                                             "tanh(0) + abs(-1) + floor(1.5) + ceil(0.5) + round(0.4) + min(1, 2) + max(1, 2) + pi - pi"));
  setup.values.set("regions/fluid/patches/outlet/p/value", 0);
  setup.values.setExpression("regions/fluid/patches/outlet/p/value", "check - check");
  Parameters::resolve(setup);
  ASSERT_DOUBLE_EQ(*Parameters::Table(setup.parameters).value("check"), 28);
  const EffectiveCase effective = solver->interpret(setup);
  DictBuilder files;
  const QList<Issue> issues = solver->generate(effective, files);
  ASSERT_FALSE(hasErrors(issues)) << issues.first().message.toStdString();
  const Expression::Syntax syntax = ParameterReferences::syntaxFor(*adapter);
  QMap<QString, QByteArray> texts = ParameterReferences::render(*solver, setup, files, syntax);
  texts.insert(ParameterReferences::kFile, ParameterReferences::parametersFile(setup, syntax));

  QTemporaryDir dir;
  dir.setAutoRemove(!qEnvironmentVariableIsSet("STORM_KEEP_CASE"));
  if (!dir.autoRemove())
    qWarning() << "Case kept in" << dir.path();
  QString error;
  for (auto it = texts.cbegin(); it != texts.cend(); ++it)
    ASSERT_TRUE(writeCaseFile(dir.path(), it.key(), it.value(), &error)) << error.toStdString();
  ASSERT_TRUE(QFile::copy(QDir(environment.root()).filePath("tutorials/" + tutorial + "/system/blockMeshDict"),
                          dir.filePath("system/blockMeshDict")));
  EXPECT_EQ(expanded(bashrc, variant, dir.path(), "system/caseParameters", "check"), "28");
  EXPECT_EQ(expanded(bashrc, variant, dir.path(), "0/U", "boundaryField/inlet/value"), "uniform ( 10 0 0 )");
  EXPECT_EQ(expanded(bashrc, variant, dir.path(), "0/U", "internalField"), "uniform ( 5 0 0 )");
  EXPECT_EQ(expanded(bashrc, variant, dir.path(), "0/k", "boundaryField/inlet/value"), "uniform 0.375");
  EXPECT_EQ(expanded(bashrc, variant, dir.path(), "system/controlDict", "endTime"), "3");

  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  QList<Command> steps{{"blockMesh", {}, {}, false}};
  steps += solver->runSteps(effective);
  for (const Command &step : steps) {
    if (step.restoresInitialFields()) {
      ASSERT_TRUE(restoreInitialFields(dir.path(), &error)) << error.toStdString();
      continue;
    }
    ASSERT_TRUE(runner.run(step.program, step.arguments, dir.path(), step.parallelizable ? processors : 1));
    ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 600000));
    ASSERT_EQ(runner.state(), FoamJobRunner::State::Completed)
        << step.program.toStdString() << ": " << readFile(runner.logFilePath()).right(2000).toStdString();
  }
  EXPECT_TRUE(QFile::exists(dir.filePath("3/U")));
  // Decomposed and put together again with the parameters' values
  if (processors > 1)
    EXPECT_TRUE(QFile::exists(dir.filePath("processor1/3/U")));

  // Edited by hand: every file follows
  QFile file(dir.filePath(ParameterReferences::kFile));
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  QString edited = QString::fromUtf8(file.readAll());
  file.close();
  edited.replace(QRegularExpression("\\nUin +10;"), "\nUin             4;");
  ASSERT_TRUE(writeCaseFile(dir.path(), ParameterReferences::kFile, edited.toUtf8(), &error));
  EXPECT_EQ(expanded(bashrc, variant, dir.path(), "0/U", "boundaryField/inlet/value"), "uniform ( 4 0 0 )");
  EXPECT_EQ(expanded(bashrc, variant, dir.path(), "0/k", "boundaryField/inlet/value"), "uniform 0.06");
}

} // namespace

// Set STORM_TEST_BASHRC to an installed ESI OpenFOAM's etc/bashrc to run this
TEST(ParameterReferencesInstallTest, ACaseWithParametersRunsAndFollowsThemOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runParameterised(bashrc, FoamEnvironment::Variant::Esi, "incompressible/simpleFoam/pitzDaily", 2);
}

// Foundation's #calc compiles C++: this needs the installation's compiler
TEST(ParameterReferencesInstallTest, ACaseWithParametersRunsAndFollowsThemOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  // Serial: 12's decomposePar here cannot load its scotch library, whatever the case
  runParameterised(bashrc, FoamEnvironment::Variant::Foundation, "incompressibleFluid/pitzDailySteady", 1);
}

#include <gtest/gtest.h>

#include "cfdengine/WriteSettings.h"
#include "cfdengine/solvers/scope/ValueStore.h"

TEST(WriteSettingsTest, DefaultsAreBinaryAndOpenFoamsUsualOnes) {
  const ValueStore none;
  EXPECT_EQ(WriteSettings::controlDictLines(WriteSettings::lookupIn(none)),
            QStringLiteral("writeFormat     binary;\n"
                           "writePrecision  6;\n"
                           "writeCompression off;\n"
                           "timeFormat      general;\n"
                           "timePrecision   6;\n"
                           "purgeWrite      0;\n"
                           "runTimeModifiable true;\n"));
}

TEST(WriteSettingsTest, ValuesOutsideWhatASettingTakesAreItsDefaultOrLimit) {
  ValueStore values;
  values.set("case/write/writeFormat", "text");
  values.set("case/write/writePrecision", 99);
  values.set("case/write/purgeWrite", -2);
  values.set("case/write/runTimeModifiable", "yes");
  const auto lookup = WriteSettings::lookupIn(values);
  EXPECT_EQ(WriteSettings::value(lookup, "writeFormat").toString(), QStringLiteral("binary"));
  EXPECT_EQ(WriteSettings::value(lookup, "writePrecision").toInt(), 20);
  EXPECT_EQ(WriteSettings::value(lookup, "purgeWrite").toInt(), 0);
  EXPECT_TRUE(WriteSettings::value(lookup, "runTimeModifiable").toBool());
}

// What the panel draws: each with its type, choices, path, and what it does
TEST(WriteSettingsTest, TheViewDescribesEverySetting) {
  ValueStore values;
  values.set("case/write/timeFormat", "fixed");
  const QVariantList view = WriteSettings::view(WriteSettings::lookupIn(values));
  ASSERT_EQ(view.size(), WriteSettings::all().size());
  for (const QVariant &entry : view) {
    const QVariantMap spec = entry.toMap();
    EXPECT_FALSE(spec["description"].toString().isEmpty()) << spec["key"].toString().toStdString();
    EXPECT_EQ(spec["path"].toString(), "case/write/" + spec["key"].toString());
    if (spec["key"] == "timeFormat") {
      EXPECT_EQ(spec["value"].toString(), QStringLiteral("fixed"));
      EXPECT_EQ(spec["enum"].toStringList(), (QStringList{"general", "fixed", "scientific"}));
    }
  }
}

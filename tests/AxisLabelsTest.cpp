#include <gtest/gtest.h>

#include "cfdengine/AxisLabels.h"

// Neighbouring labels differ: a monitor of T between 303.1 and 303.3 K read 303.2 at every
// tick, and the results legend wrote 303 K as "303."
TEST(AxisLabelsTest, EachLabelHasTheDigitsItsSpacingNeeds) {
  using AxisLabels::label;
  EXPECT_EQ(label(303.15, 303.3, 0.05), "303.15");
  EXPECT_EQ(label(303.2, 303.3, 0.05), "303.20");
  EXPECT_EQ(label(303.2, 303.3, 0.2), "303.2");
  EXPECT_EQ(label(303, 360, 15), "303");
  EXPECT_EQ(label(345, 360, 15), "345");
  EXPECT_EQ(label(2, 10, 1), "2");
  // A step a hair under a power of ten counts as it
  EXPECT_EQ(label(0.3, 1, 0.09999999), "0.3");
  // Large and small values in g notation, with their changing digit
  EXPECT_EQ(label(101325, 101400, 25), "101325");
  EXPECT_EQ(label(1.2e6, 1.5e6, 1e5), "1.2e+06");
  EXPECT_EQ(label(1.25e6, 1.5e6, 5e4), "1.25e+06");
  EXPECT_EQ(label(1.5e-4, 2e-4, 1e-5), "0.00015");
  // No -0
  EXPECT_EQ(label(-1e-17, 1, 0.5), "0.0");
  EXPECT_EQ(label(-1e-17, 1, 0.5), label(0, 1, 0.5));
  // Nothing to go by
  EXPECT_EQ(AxisLabels::format(1, 0), "%g");
}

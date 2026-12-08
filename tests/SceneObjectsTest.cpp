#include <gtest/gtest.h>

#include "SceneObjects.h"

using namespace SceneObjects;

TEST(SceneObjectsTest, KeysNameEachKindAndParseBack) {
  EXPECT_EQ(stlKey("Housing"), "stl:Housing");
  EXPECT_EQ(partKey("Combined", "CPU_1"), "part:Combined/CPU_1");
  EXPECT_EQ(bodyKey("heatsink", 12), "body:heatsink/12");
  EXPECT_EQ(regionKey("fluid"), "region:fluid");
  EXPECT_EQ(patchKey("fluid/walls"), "patch:fluid/walls");

  const Key part = parse("part:Combined/CPU_1");
  EXPECT_EQ(part.kind, Kind::Part);
  EXPECT_EQ(part.owner, "Combined");
  EXPECT_EQ(part.piece, "CPU_1");
  // A mesh patch keeps its region in its name
  const Key patch = parse("patch:fluid/walls");
  EXPECT_EQ(patch.kind, Kind::Patch);
  EXPECT_EQ(patch.owner, "fluid/walls");
  EXPECT_EQ(parse("body:heatsink/3").piece, "3");

  for (const char *broken : {"", "stl:", "part:Combined", "part:/x", "part:Combined/", "body:a/x", "body:a/-1", "mesh:x", "Housing"})
    EXPECT_FALSE(parse(broken).isValid()) << broken;
}

TEST(SceneObjectsTest, ContainersHoldTheirPiecesOnly) {
  EXPECT_TRUE(contains("stl:Combined", "part:Combined/CPU_1"));
  EXPECT_FALSE(contains("stl:Combined", "part:Other/CPU_1"));
  EXPECT_TRUE(contains("cad:heatsink", "body:heatsink/0"));
  EXPECT_FALSE(contains("cad:heatsink", "part:heatsink/0"));
  EXPECT_TRUE(contains("region:fluid", "patch:fluid/walls"));
  // A region's name is a whole word before the slash, not any start of the patch's name
  EXPECT_FALSE(contains("region:flu", "patch:fluid/walls"));
  // A mesh of one region has patches in no region
  EXPECT_FALSE(contains("region:fluid", "patch:walls"));
  // A piece holds nothing but itself
  EXPECT_FALSE(contains("part:Combined/CPU_1", "stl:Combined"));
  EXPECT_TRUE(contains("patch:inlet", "patch:inlet"));

  EXPECT_TRUE(coveredBy({"patch:inlet", "cad:heatsink"}, "body:heatsink/4"));
  EXPECT_FALSE(coveredBy({}, "body:heatsink/4"));
  EXPECT_TRUE(isGeometry("body:heatsink/4"));
  EXPECT_TRUE(isGeometry("stl:x"));
  EXPECT_FALSE(isGeometry("patch:fluid/walls"));
  EXPECT_FALSE(isGeometry("region:fluid"));
}

TEST(SceneObjectsTest, XrayGhostsWhatItsScopeCoversButNeverTheSelection) {
  Inspection inspection;
  const QStringList selection{"body:heatsink/2"};
  // Off, everything shows as its eye says
  EXPECT_EQ(inspection.look("body:heatsink/1", true, selection), Look::Normal);
  EXPECT_EQ(inspection.look("body:heatsink/1", false, selection), Look::Hidden);

  inspection.xray = true;
  EXPECT_EQ(inspection.look("body:heatsink/1", true, selection), Look::Ghost);
  EXPECT_EQ(inspection.look("patch:fluid/walls", true, selection), Look::Ghost);
  EXPECT_EQ(inspection.look("body:heatsink/2", true, selection), Look::Normal);
  // A region selected keeps each of its patches solid
  EXPECT_EQ(inspection.look("patch:fluid/walls", true, {"region:fluid"}), Look::Normal);
  // Nothing selected: X-ray ghosts the whole scope
  EXPECT_EQ(inspection.look("part:Combined/CPU_1", true, {}), Look::Ghost);
  // An eye that hides stays hidden
  EXPECT_EQ(inspection.look("body:heatsink/1", false, selection), Look::Hidden);

  inspection.scope = "geometry";
  EXPECT_EQ(inspection.look("part:Combined/CPU_1", true, selection), Look::Ghost);
  EXPECT_EQ(inspection.look("patch:fluid/walls", true, selection), Look::Normal);
  inspection.scope = "mesh";
  EXPECT_EQ(inspection.look("part:Combined/CPU_1", true, selection), Look::Normal);
  EXPECT_EQ(inspection.look("patch:fluid/walls", true, selection), Look::Ghost);

  // Ghosts are not clicked unless asked for, so a click reaches what is inside them
  inspection.scope = "others";
  EXPECT_FALSE(inspection.pickable("body:heatsink/1", true, selection));
  EXPECT_TRUE(inspection.pickable("body:heatsink/2", true, selection));
  inspection.ghostsPickable = true;
  EXPECT_TRUE(inspection.pickable("body:heatsink/1", true, selection));
  EXPECT_FALSE(inspection.pickable("body:heatsink/1", false, selection));
}

TEST(SceneObjectsTest, IsolationHidesTheRestWithoutTouchingTheEyes) {
  Inspection inspection;
  inspection.isolated = {"cad:heatsink", "patch:inlet"};
  EXPECT_TRUE(inspection.isolating());
  EXPECT_EQ(inspection.look("body:heatsink/7", true, {}), Look::Normal);
  EXPECT_EQ(inspection.look("patch:inlet", true, {}), Look::Normal);
  EXPECT_EQ(inspection.look("patch:outlet", true, {}), Look::Hidden);
  EXPECT_EQ(inspection.look("part:Combined/CPU_1", true, {}), Look::Hidden);
  // Isolating something its eye hides does not show it: the eye is the user's
  EXPECT_EQ(inspection.look("body:heatsink/7", false, {}), Look::Hidden);
  // With X-ray too, what is isolated and not selected is ghosted
  inspection.xray = true;
  EXPECT_EQ(inspection.look("body:heatsink/7", true, {"body:heatsink/1"}), Look::Ghost);
  EXPECT_EQ(inspection.look("body:heatsink/1", true, {"body:heatsink/1"}), Look::Normal);

  // Once the scene changed, what is gone leaves isolation, and nothing left ends it
  inspection.keepIsolated({"cad:heatsink", "stl:Combined"});
  EXPECT_EQ(inspection.isolated, QStringList{"cad:heatsink"});
  inspection.keepIsolated({"stl:Combined"});
  EXPECT_FALSE(inspection.isolating());
  inspection.xray = false;
  EXPECT_EQ(inspection.look("patch:outlet", true, {}), Look::Normal);
}

TEST(SceneObjectsTest, ClickingTheSameSpotAgainSelectsWhatIsBehind) {
  PickCycle cycle;
  const QStringList under{"body:enclosure/0", "body:enclosure/5", "part:board/CPU"};
  EXPECT_EQ(cycle.pick({100, 100}, under), "body:enclosure/0");
  EXPECT_EQ(cycle.index(), 0);
  EXPECT_EQ(cycle.count(), 3);
  // A pixel or two off is the same spot
  EXPECT_EQ(cycle.pick({102, 99}, under), "body:enclosure/5");
  EXPECT_EQ(cycle.pick({101, 100}, under), "part:board/CPU");
  // Past the farthest, back to the nearest
  EXPECT_EQ(cycle.pick({100, 100}, under), "body:enclosure/0");
  // Elsewhere starts at the nearest again
  EXPECT_EQ(cycle.pick({100, 100}, under), "body:enclosure/5");
  EXPECT_EQ(cycle.pick({300, 40}, under), "body:enclosure/0");
  // Other things under the same spot (something hidden since) start again too
  EXPECT_EQ(cycle.pick({300, 40}, {"body:enclosure/5", "part:board/CPU"}), "body:enclosure/5");
  // Nothing under it clears it
  EXPECT_EQ(cycle.pick({300, 40}, {}), QString());
  EXPECT_EQ(cycle.count(), 0);
  EXPECT_EQ(cycle.index(), -1);
}

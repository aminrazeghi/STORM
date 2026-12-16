# Writes STORM's volume-of-fluid examples: examples/<id>/{example.json, project.json, case/}.
# The dam break's mesh is OpenFOAM-v2606's damBreak tutorial's, read from OPENFOAM_TUTORIALS
# (default /usr/lib/openfoam/openfoam2606/tutorials); the mixing tank's STLs are
# mixing_tank.py's. The pictures (preview.png) are taken in STORM after a run, not here.
# Run from anywhere: python3 scripts/examples/make_vof_examples.py
import json, math, os, subprocess

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "examples")
TUTORIALS = os.environ.get("OPENFOAM_TUTORIALS", "/usr/lib/openfoam/openfoam2606/tutorials")
HEADER = """/*--------------------------------*- C++ -*----------------------------------*\\
  STORM example: %s
\\*---------------------------------------------------------------------------*/
FoamFile
{
    version     2.0;
    format      ascii;
    class       dictionary;
    object      blockMeshDict;
}
// * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * //

"""

def box2d(title, x0, x1, z0, z1, nx, nz, thickness, patches):
    """A 2-D box in the x-z plane, one cell thick in y; patches maps each side
    (xMin, xMax, zMin, zMax) to its patch name and type; front and back are empty."""
    y0, y1 = -thickness / 2, thickness / 2
    v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
         (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    faces = {"xMin": "(0 4 7 3)", "xMax": "(1 2 6 5)", "zMin": "(0 3 2 1)", "zMax": "(4 5 6 7)"}
    text = HEADER % title + "scale   1;\n\nvertices\n(\n"
    text += "".join("    (%.9g %.9g %.9g)\n" % p for p in v) + ");\n\n"
    text += "blocks\n(\n    hex (0 1 2 3 4 5 6 7) (%d 1 %d) simpleGrading (1 1 1)\n);\n\nedges\n(\n);\n\nboundary\n(\n" % (nx, nz)
    grouped = {}
    for side, (name, kind) in patches.items():
        grouped.setdefault((name, kind), []).append(faces[side])
    for (name, kind), fs in grouped.items():
        text += "    %s\n    {\n        type %s;\n        faces\n        (\n%s        );\n    }\n" % (
            name, kind, "".join("            %s\n" % f for f in fs))
    text += "    frontAndBack\n    {\n        type empty;\n        faces\n        (\n            (0 1 5 4)\n            (3 7 6 2)\n        );\n    }\n"
    text += ");\n\nmergePatchPairs\n(\n);\n\n// ************************************************************************* //\n"
    return text

def box3d(title, low, high, cells, patches):
    """A 3-D box of hexahedra; patches maps each side (xMin ... zMax) to its patch name and type"""
    (x0, y0, z0), (x1, y1, z1) = low, high
    v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
         (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    faces = {"xMin": "(0 4 7 3)", "xMax": "(1 2 6 5)", "yMin": "(0 1 5 4)", "yMax": "(3 7 6 2)",
             "zMin": "(0 3 2 1)", "zMax": "(4 5 6 7)"}
    text = HEADER % title + "scale   1;\n\nvertices\n(\n"
    text += "".join("    (%.9g %.9g %.9g)\n" % q for q in v) + ");\n\n"
    text += "blocks\n(\n    hex (0 1 2 3 4 5 6 7) (%d %d %d) simpleGrading (1 1 1)\n);\n\nedges\n(\n);\n\nboundary\n(\n" % tuple(cells)
    grouped = {}
    for side, (name, kind) in patches.items():
        grouped.setdefault((name, kind), []).append(faces[side])
    for (name, kind), fs in grouped.items():
        text += "    %s\n    {\n        type %s;\n        faces\n        (\n%s        );\n    }\n" % (
            name, kind, "".join("            %s\n" % f for f in fs))
    text += ");\n\nmergePatchPairs\n(\n);\n\n// ************************************************************************* //\n"
    return text

def phases(v, region, first, second, sigma):
    """interFoam's two phases: first is the one whose fraction is solved"""
    v["regions/%s/phases/%s/material" % (region, first[0])] = first[1]
    v["regions/%s/phases/%s/material" % (region, second[0])] = second[1]
    # A pair is keyed by its phases in alphabetical order (ScopePath::pairKey)
    a, b = sorted((first[0], second[0]))
    v["regions/%s/pairs/phases/%s+%s/sigma" % (region, a, b)] = sigma

def wall(v, region, patch, slip=False):
    v["regions/%s/patches/%s/role" % (region, patch)] = "wall"
    v["regions/%s/patches/%s/preset/kind" % (region, patch)] = "wall"
    v["regions/%s/patches/%s/preset/mode" % (region, patch)] = "slip" if slip else "noSlip"
    v["regions/%s/patches/%s/U/type" % (region, patch)] = "slip" if slip else "noSlip"

def atmosphere(v, region, patch, liquid):
    """The Atmosphere preset: air flows back in, the pressure at 0"""
    p = "regions/%s/patches/%s/" % (region, patch)
    v[p + "role"] = "opening"
    v[p + "preset/kind"] = "atmosphere"
    v[p + "preset/pressure"] = 0
    v[p + "U/type"] = "pressureInletOutletVelocity"
    v[p + "p_rgh/type"] = "totalPressure"
    v[p + "p_rgh/p0"] = 0
    v[p + "alpha.%s/type" % liquid] = "inletOutlet"
    v[p + "alpha.%s/inletValue" % liquid] = 0
    v[p + "alpha.%s/value" % liquid] = 0

def empty(v, region, patch):
    v["regions/%s/patches/%s/role" % (region, patch)] = "empty"

def region_item(v, region, collection, item, selector, values):
    base = "regions/%s/%s/%s/" % (region, collection, item)
    v[base + "selector"] = selector
    for field, value in values.items():
        v[base + "values/" + field] = value

# A blockMeshDict in the case, brought in by Import Mesh as the user would (its format
# blockMesh), so it meshes, and shows, as an imported mesh does
BLOCK_MESH = {"mesh": "import", "meshImport": {"format": "blockMesh", "file": "system/blockMeshDict"}}


def write_example(ident, example, project, block_mesh=None, readme=None):
    d = os.path.join(ROOT, ident)
    os.makedirs(d, exist_ok=True)
    json.dump(example, open(os.path.join(d, "example.json"), "w"), indent=2, ensure_ascii=False)
    open(os.path.join(d, "example.json"), "a").write("\n")
    json.dump(project, open(os.path.join(d, "project.json"), "w"), indent=1, ensure_ascii=False)
    open(os.path.join(d, "project.json"), "a").write("\n")
    case = os.path.join(d, "case")
    os.makedirs(case, exist_ok=True)
    open(os.path.join(case, "case.foam"), "w").close()
    if block_mesh:
        os.makedirs(os.path.join(case, "system"), exist_ok=True)
        open(os.path.join(case, "system", "blockMeshDict"), "w").write(block_mesh)
    if readme:
        open(os.path.join(case, "README.md"), "w").write(readme)

def physics(region, patches, collections, values, materials=()):
    return {"format": 3,
            "tree": {"regions": [{"name": region, "type": "fluid", "patches": patches, "collections": collections}],
                     "collections": {}},
            "materials": list(materials), "values": values}

R = "fluid"

# The tutorials' 2-D meshes leave their front and back to blockMesh's default patch,
# defaultFaces; the examples name it after what it is, as the other 2-D ones do
def front_and_back(dict_text):
    end = dict_text.rstrip().rfind("\n// *")
    patch = "defaultPatch\n{\n    name frontAndBack;\n    type empty;\n}\n\n"
    return dict_text[:end + 1] + patch + dict_text[end + 1:] if end >= 0 else dict_text + "\n" + patch

# ── Dam break: OpenFOAM's interFoam/laminar/damBreak ──
v = {"case/run/processors": 1, "case/time/endTime": 1, "case/time/deltaT": 0.001, "case/time/writeInterval": 0.02,
     "case/time/maxCo": 1, "case/time/maxAlphaCo": 1, "case/time/maxDeltaT": 1,
     "regions/fluid/modules/turbulence/model": "laminar", "regions/fluid/modules/gravity/g": [0, -9.81, 0]}
phases(v, R, ("water", "Water"), ("air", "Air"), 0.07)
for w in ("leftWall", "rightWall", "lowerWall"):
    wall(v, R, w)
atmosphere(v, R, "atmosphere", "water")
empty(v, R, "frontAndBack")
region_item(v, R, "initialization", "waterColumn", {"type": "box", "min": [0, 0, 0], "max": [0.1461, 0.292, 0.0146]}, {"alpha.water": 1})
dam = front_and_back(open(os.path.join(TUTORIALS, "multiphase/interFoam/laminar/damBreak/damBreak/system/blockMeshDict")).read())
write_example("damBreak",
    {"title": "Dam Break", "description": "A column of water collapses onto an obstacle in a tank open at the top, laminar interFoam",
     "source": "OpenFOAM-v2606 tutorials: multiphase/interFoam/laminar/damBreak", **BLOCK_MESH},
    {"solver": "interFoam",
     "physics": physics(R, ["leftWall", "rightWall", "lowerWall", "atmosphere", "frontAndBack"],
                        {"phases": ["water", "air"], "initialization": ["waterColumn"], "addons.phaseVolume": ["phaseVolumes"]}, v)},
    dam)

# ── Sloshing tank: a closed tank, the water's surface tilted 10° at the start ──
tilt = math.radians(10)
v = {"case/run/processors": 1, "case/time/endTime": 6, "case/time/deltaT": 0.001, "case/time/writeInterval": 0.05,
     "case/time/maxCo": 0.5, "case/time/maxAlphaCo": 0.5, "case/time/maxDeltaT": 0.01,
     "regions/fluid/modules/turbulence/model": "laminar",
     "regions/fluid/operating/pRefPoint": [0.5, 0, 0.55], "regions/fluid/operating/pRefValue": 0}
phases(v, R, ("water", "Water"), ("air", "Air"), 0.07)
wall(v, R, "walls")
empty(v, R, "frontAndBack")
region_item(v, R, "initialization", "water",
            {"type": "level", "point": [0.5, 0, 0.25], "normal": [round(math.sin(tilt), 4), 0, round(math.cos(tilt), 4)]},
            {"alpha.water": 1})
v["regions/fluid/addons.probes/wallGauges/fields"] = ["alpha.water", "p_rgh"]
v["regions/fluid/addons.probes/wallGauges/points"] = [[0.01, 0, 0.3], [0.99, 0, 0.3]]
write_example("sloshingTank",
    {"title": "Sloshing Tank", "description": "Water released with its surface tilted 10° sloshes in a closed tank, laminar interFoam",
     "source": "STORM: a 1 m × 0.6 m tank, water 0.25 m deep", **BLOCK_MESH},
    {"solver": "interFoam",
     "physics": physics(R, ["walls", "frontAndBack"],
                        {"phases": ["water", "air"], "initialization": ["water"], "addons.phaseVolume": ["phaseVolumes"],
                         "addons.probes": ["wallGauges"]}, v)},
    box2d("Sloshing Tank", 0, 1, 0, 0.6, 100, 60, 0.01,
          {"xMin": ("walls", "wall"), "xMax": ("walls", "wall"), "zMin": ("walls", "wall"), "zMax": ("walls", "wall")}))

# ── Rising bubble: Hysing et al. (2009), test case 1 ──
# The step at most 0.5 ms: surface tension's capillary waves need dt < sqrt(rho dx^3 / (2 pi sigma)),
# 2.6 ms here, and 10 ms steps left the bubble 10% slow
v = {"case/run/processors": 1, "case/time/endTime": 3, "case/time/deltaT": 0.0005, "case/time/writeInterval": 0.05,
     "case/time/maxCo": 0.5, "case/time/maxAlphaCo": 0.5, "case/time/maxDeltaT": 0.0005,
     "regions/fluid/modules/turbulence/model": "laminar", "regions/fluid/modules/gravity/g": [0, 0, -0.98],
     "regions/fluid/initialFields/alpha.liquid": 1,
     "regions/fluid/operating/pRefPoint": [0.5, 0, 1.95], "regions/fluid/operating/pRefValue": 0}
phases(v, R, ("liquid", "Heavy liquid"), ("bubble", "Light liquid"), 24.5)
wall(v, R, "topAndBottom")
wall(v, R, "sides", slip=True)
empty(v, R, "frontAndBack")
region_item(v, R, "initialization", "bubble", {"type": "sphere", "centre": [0.5, 0, 0.5], "radius": 0.25}, {"alpha.liquid": 0})
v["regions/fluid/addons.probes/aboveBubble/fields"] = ["alpha.liquid", "U"]
v["regions/fluid/addons.probes/aboveBubble/points"] = [[0.5, 0, 1.0]]
mats = [{"name": "Heavy liquid", "kind": "incompressibleFluid", "properties": {"nu": 0.01, "rho": 1000}},
        {"name": "Light liquid", "kind": "incompressibleFluid", "properties": {"nu": 0.01, "rho": 100}}]
write_example("risingBubble",
    {"title": "Rising Bubble", "description": "A bubble rises and deforms in a heavier liquid: the Hysing et al. benchmark, test case 1, laminar interFoam",
     "source": "Hysing et al., Int. J. Numer. Meth. Fluids 60 (2009) 1259-1288, test case 1", **BLOCK_MESH},
    {"solver": "interFoam",
     "physics": physics(R, ["topAndBottom", "sides", "frontAndBack"],
                        {"phases": ["liquid", "bubble"], "initialization": ["bubble"], "addons.phaseVolume": ["phaseVolumes"],
                         "addons.probes": ["aboveBubble"]}, v, mats)},
    box2d("Rising Bubble", 0, 1, 0, 2, 80, 160, 0.0125,
          {"xMin": ("sides", "wall"), "xMax": ("sides", "wall"), "zMin": ("topAndBottom", "wall"), "zMax": ("topAndBottom", "wall")}))

# ── Droplet impact: a 4 mm drop at 2 m/s into a pool 10 mm deep ──
v = {"case/run/processors": 4, "case/time/endTime": 0.02, "case/time/deltaT": 1e-05, "case/time/writeInterval": 0.0005,
     "case/time/maxCo": 0.5, "case/time/maxAlphaCo": 0.5, "case/time/maxDeltaT": 5e-05,
     "regions/fluid/modules/turbulence/model": "laminar"}
phases(v, R, ("water", "Water"), ("air", "Air"), 0.07)
wall(v, R, "walls")
atmosphere(v, R, "atmosphere", "water")
empty(v, R, "frontAndBack")
region_item(v, R, "initialization", "pool", {"type": "level", "point": [0, 0, 0.01], "normal": [0, 0, 1]}, {"alpha.water": 1})
region_item(v, R, "initialization", "drop", {"type": "sphere", "centre": [0, 0, 0.016], "radius": 0.002},
            {"alpha.water": 1, "U": [0, 0, -2]})
write_example("dropletImpact",
    {"title": "Droplet Impact", "description": "A 4 mm water drop hits a pool at 2 m/s and throws up a crown and a jet, laminar interFoam",
     "source": "STORM: a 40 mm × 30 mm section, the pool 10 mm deep", **BLOCK_MESH},
    {"solver": "interFoam",
     "physics": physics(R, ["walls", "atmosphere", "frontAndBack"],
                        {"phases": ["water", "air"], "initialization": ["pool", "drop"], "addons.phaseVolume": ["phaseVolumes"]}, v)},
    box2d("Droplet Impact", -0.02, 0.02, 0, 0.03, 160, 120, 0.00025,
          {"xMin": ("walls", "wall"), "xMax": ("walls", "wall"), "zMin": ("walls", "wall"), "zMax": ("atmosphere", "patch")}))

# ── Weir overflow: OpenFOAM's interFoam/RAS/weirOverflow, a free-surface inlet and outlet ──
v = {"case/run/processors": 1, "case/time/endTime": 60, "case/time/deltaT": 0.001, "case/time/writeInterval": 1,
     "case/time/maxCo": 0.2, "case/time/maxAlphaCo": 0.2, "case/time/maxDeltaT": 1,
     "regions/fluid/modules/turbulence/model": "kEpsilon", "regions/fluid/modules/gravity/g": [0, -9.81, 0],
     "regions/fluid/initialFields/k": 0.00414, "regions/fluid/initialFields/epsilon": 4.39e-05}
phases(v, R, ("water", "Water"), ("air", "Air"), 0.07)
inlet = "regions/fluid/patches/inlet/"
v[inlet + "role"] = "inlet"
v[inlet + "preset/kind"] = "freeSurfaceInlet"
v[inlet + "preset/flowRate"] = 75
v[inlet + "U/type"] = "variableHeightFlowRateInletVelocity"
v[inlet + "U/flowRate"] = 75
v[inlet + "alpha.water/type"] = "variableHeightFlowRate"
v[inlet + "alpha.water/lowerBound"] = 0
v[inlet + "alpha.water/upperBound"] = 1
v[inlet + "p_rgh/type"] = "fixedFluxPressure"
v[inlet + "k/type"] = "fixedValue"
v[inlet + "k/value"] = 0.00414
v[inlet + "epsilon/type"] = "fixedValue"
v[inlet + "epsilon/value"] = 4.39e-05
outlet = "regions/fluid/patches/outlet/"
v[outlet + "role"] = "outlet"
v[outlet + "preset/kind"] = "freeSurfaceOutlet"
v[outlet + "U/type"] = "inletOutlet"
v[outlet + "U/inletValue"] = [0, 0, 0]
v[outlet + "p_rgh/type"] = "zeroGradient"
v[outlet + "alpha.water/type"] = "zeroGradient"
wall(v, R, "lowerWall")
atmosphere(v, R, "atmosphere", "water")
empty(v, R, "frontAndBack")
region_item(v, R, "initialization", "upstream", {"type": "box", "min": [-18, 0, -0.5], "max": [0, 20, 0.5]}, {"alpha.water": 1})
weir = front_and_back(open(os.path.join(TUTORIALS, "multiphase/interFoam/RAS/weirOverflow/system/blockMeshDict")).read())
write_example("weirOverflow",
    {"title": "Weir Overflow", "description": "75 m³/s of water flows over a weir and down a spillway into a channel, k-ε interFoam with a free-surface inlet and outlet",
     "source": "OpenFOAM-v2606 tutorials: multiphase/interFoam/RAS/weirOverflow", **BLOCK_MESH},
    {"solver": "interFoam",
     "physics": physics(R, ["inlet", "outlet", "lowerWall", "atmosphere", "frontAndBack"],
                        {"phases": ["water", "air"], "initialization": ["upstream"], "addons.phaseVolume": ["phaseVolumes"]}, v)},
    weir)

# ── Dam break in 3-D, the mesh refined at the free surface as it runs ──
# One level: with two, the splash off the far wall (at about 0.35 s) took steps of 0.14 ms on
# ── Four-phase dam break: OpenFOAM's multiphaseInterFoam/laminar/damBreak4phase ──
def multiphase_atmosphere(v, region, patch, names):
    """The Atmosphere preset where every phase has a fraction: the last (the gas) flows back in"""
    p = "regions/%s/patches/%s/" % (region, patch)
    v[p + "role"] = "opening"
    v[p + "preset/kind"] = "atmosphere"
    v[p + "preset/pressure"] = 0
    v[p + "U/type"] = "pressureInletOutletVelocity"
    v[p + "p_rgh/type"] = "totalPressure"
    v[p + "p_rgh/p0"] = 0
    for name in names:
        gas = 1 if name == names[-1] else 0
        v[p + "alpha.%s/type" % name] = "inletOutlet"
        v[p + "alpha.%s/inletValue" % name] = gas
        v[p + "alpha.%s/value" % name] = gas

four = [("water", "Water"), ("oil", "Oil"), ("mercury", "Mercury"), ("air", "Air")]
v = {"case/run/processors": 1, "case/time/endTime": 2, "case/time/deltaT": 0.001, "case/time/writeInterval": 0.02,
     "case/time/maxCo": 0.5, "case/time/maxAlphaCo": 0.5, "case/time/maxDeltaT": 1,
     "regions/fluid/modules/turbulence/model": "laminar", "regions/fluid/modules/gravity/g": [0, -9.81, 0],
     "regions/fluid/initialFields/alpha.air": 1,
     # The tutorial's momentum convection: linear upwind splashes more oil out of the top
     "regions/fluid/numerics/fvSchemes/divSchemes/div(rhoPhi,U)": "Gauss upwind"}
names = [n for n, _ in four]
for name, material in four:
    v["regions/%s/phases/%s/material" % (R, name)] = material
# The tutorial's sigmas: 0.07 for every pair
for i in range(len(names)):
    for j in range(i + 1, len(names)):
        a, b = sorted((names[i], names[j]))
        v["regions/%s/pairs/phases/%s+%s/sigma" % (R, a, b)] = 0.07
for w in ("leftWall", "rightWall", "lowerWall"):
    wall(v, R, w)
    # The tutorial's walls: 90 degrees for every pair (alphaContactAngle, thetaProperties)
    for name in names:
        v["regions/%s/patches/%s/alpha.%s/type" % (R, w, name)] = "multiphaseContactAngle"
        v["regions/%s/patches/%s/alpha.%s/theta0" % (R, w, name)] = 90
multiphase_atmosphere(v, R, "atmosphere", names)
empty(v, R, "frontAndBack")
# The tutorial's three boxes, in its order: mercury's last, under the water
boxes = [("waterColumn", "water", [0, 0, -1], [0.1461, 0.292, 1]),
         ("oilColumn", "oil", [0.1461, 0, -1], [0.2922, 0.292, 1]),
         ("mercuryPool", "mercury", [0, 0, -1], [0.1461, 0.1, 1])]
for item, phase, low, high in boxes:
    region_item(v, R, "initialization", item, {"type": "box", "min": low, "max": high},
                {"alpha." + n: (1 if n == phase else 0) for n in names})
oil = {"name": "Oil", "kind": "incompressibleFluid", "properties": {"nu": 1e-06, "rho": 500}}
mercury = {"name": "Mercury", "kind": "incompressibleFluid", "properties": {"nu": 1.125e-07, "rho": 13529}}
dam4 = front_and_back(open(os.path.join(TUTORIALS, "multiphase/multiphaseInterFoam/laminar/damBreak4phase/system/blockMeshDict")).read())
write_example("damBreak4phase",
    {"title": "Four-Phase Dam Break", "description": "Columns of water and oil over a pool of mercury collapse in a tank open to the air: four phases, laminar multiphaseInterFoam",
     "source": "OpenFOAM-v2606 tutorials: multiphase/multiphaseInterFoam/laminar/damBreak4phase", **BLOCK_MESH},
    {"solver": "multiphaseInterFoam",
     "physics": physics(R, ["leftWall", "rightWall", "lowerWall", "atmosphere", "frontAndBack"],
                        {"phases": names, "initialization": [b[0] for b in boxes], "addons.phaseVolume": ["phaseVolumes"]}, v,
                        [oil, mercury])},
    dam4)
# ── Four-phase mixer vessel: OpenFOAM's multiphaseInterFoam/laminar/mixerVessel2D ──
# The tutorial has no gravity; z, its empty direction, is up here, so gravity along it
# changes nothing in the flow (every cell's centre is at one height): a vessel lying flat
v = {"case/run/processors": 4, "case/time/endTime": 4, "case/time/deltaT": 0.001, "case/time/writeInterval": 0.125,
     "case/time/maxCo": 0.5, "case/time/maxAlphaCo": 0.5, "case/time/maxDeltaT": 1,
     "regions/fluid/modules/turbulence/model": "laminar", "regions/fluid/modules/gravity/g": [0, 0, -9.81],
     "regions/fluid/initialFields/alpha.air": 1,
     # The tutorial's numerics
     "regions/fluid/numerics/fvSchemes/divSchemes/div(rhoPhi,U)": "Gauss limitedLinearV 1",
     "regions/fluid/numerics/fvSolution/PIMPLE/momentumPredictor": False,
     "regions/fluid/numerics/fvSolution/PIMPLE/nCorrectors": 4}
for name, material in four:
    v["regions/%s/phases/%s/material" % (R, name)] = material
for i in range(len(names)):
    for j in range(i + 1, len(names)):
        a, b = sorted((names[i], names[j]))
        v["regions/%s/pairs/phases/%s+%s/sigma" % (R, a, b)] = 0.07
for w in ("rotor", "stator"):
    wall(v, R, w)
# The rotor's blades turn with its zone (Foundation's MRFnoSlip; ESI's turn by themselves)
v["regions/%s/patches/rotor/U/type" % R] = "rotatingWall"
empty(v, R, "front")
empty(v, R, "back")
# A quadrant each, the top left air
quadrants = [("water", "water", [0, 0, -1], [1, 1, 1]),
             ("oil", "oil", [0, -1, -1], [1, 0, 1]),
             ("mercury", "mercury", [-1, -1, -1], [0, 0, 1])]
for item, phase, low, high in quadrants:
    region_item(v, R, "initialization", item, {"type": "box", "min": low, "max": high},
                {"alpha." + n: (1 if n == phase else 0) for n in names})
# The mesh's own cellZone rotor, its blades' walls turning with it
rotor = "regions/fluid/addons.MRF/rotor/"
v[rotor + "cellZone"] = "rotor"
v[rotor + "origin"] = [0, 0, 0]
v[rotor + "axis"] = [0, 0, 1]
v[rotor + "omega"] = 2.2831853
mixer = subprocess.run(["m4", os.path.join(TUTORIALS, "multiphase/multiphaseInterFoam/laminar/mixerVessel2D/system/blockMeshDict.m4")],
                       check=True, capture_output=True, text=True).stdout
write_example("mixerVessel2D",
    {"title": "Mixer Vessel", "description": "Water, oil, mercury, and air, a quadrant each, stirred by a rotor in a closed vessel: four phases, laminar multiphaseInterFoam with MRF",
     "source": "OpenFOAM-v2606 tutorials: multiphase/multiphaseInterFoam/laminar/mixerVessel2D", **BLOCK_MESH},
    {"solver": "multiphaseInterFoam",
     "physics": physics(R, ["rotor", "stator", "front", "back"],
                        {"phases": names, "initialization": [q[0] for q in quadrants], "addons.phaseVolume": ["phaseVolumes"],
                         "addons.MRF": ["rotor"]}, v, [oil, mercury])},
    mixer)
# 340,000 cells, hours for the whole run
v = {"case/run/processors": 4, "case/time/endTime": 0.6, "case/time/deltaT": 0.001, "case/time/writeInterval": 0.02,
     "case/time/maxCo": 0.5, "case/time/maxAlphaCo": 0.5, "case/time/maxDeltaT": 0.01,
     "regions/fluid/modules/turbulence/model": "laminar",
     "regions/fluid/modules/vof/refineInterface": True, "regions/fluid/modules/vof/maxRefinement": 1,
     "regions/fluid/modules/vof/maxCells": 200000}
phases(v, R, ("water", "Water"), ("air", "Air"), 0.07)
wall(v, R, "walls")
atmosphere(v, R, "atmosphere", "water")
region_item(v, R, "initialization", "waterColumn", {"type": "box", "min": [0, 0, 0], "max": [0.6, 0.1875, 0.75]}, {"alpha.water": 1})
write_example("damBreak3D",
    {"title": "Dam Break 3D", "description": "A block of water collapses in a 1 m tank open at the top, the mesh refined at the free surface as it moves, laminar interFoam",
     "source": "STORM: a 32 x 32 x 32 block, the water block of OpenFOAM-12's incompressibleVoF/damBreak3D", **BLOCK_MESH},
    {"solver": "interFoam",
     "physics": physics(R, ["walls", "atmosphere"],
                        {"phases": ["water", "air"], "initialization": ["waterColumn"], "addons.phaseVolume": ["phaseVolumes"]}, v)},
    box3d("Dam Break 3D", (0, 0, 0), (1, 1, 1), (32, 32, 32),
          {"xMin": ("walls", "wall"), "xMax": ("walls", "wall"), "yMin": ("walls", "wall"), "yMax": ("walls", "wall"),
           "zMin": ("walls", "wall"), "zMax": ("atmosphere", "patch")}))

# ── Mixing tank: half full of water, a flat-blade impeller at 200 rpm in a rotating zone ──
v = {"case/run/processors": 8, "case/time/endTime": 3, "case/time/deltaT": 0.0005, "case/time/writeInterval": 0.05,
     "case/time/maxCo": 1, "case/time/maxAlphaCo": 1, "case/time/maxDeltaT": 0.001,
     "regions/fluid/modules/turbulence/model": "laminar"}
phases(v, R, ("water", "Water"), ("air", "Air"), 0.07)
wall(v, R, "tankWalls")
wall(v, R, "impeller")
v["regions/%s/patches/impeller/U/type" % R] = "rotatingWall"
atmosphere(v, R, "atmosphere", "water")
region_item(v, R, "initialization", "water", {"type": "level", "point": [0, 0, 0.15], "normal": [0, 0, 1]}, {"alpha.water": 1})
rotor = "regions/fluid/addons.MRF/rotor/"
v[rotor + "selector"] = {"type": "cylinder", "p1": [0, 0, 0.035], "p2": [0, 0, 0.085], "radius": 0.065}
v[rotor + "origin"] = [0, 0, 0]
v[rotor + "axis"] = [0, 0, 1]
v[rotor + "omega"] = round(200 * 2 * math.pi / 60, 4)
write_example("mixingTank",
    {"title": "Mixing Tank", "description": "A tank half full of water stirred by a flat-blade impeller at 200 rpm: the free surface dips into a vortex, interFoam with MRF",
     "source": "STORM: a 0.3 m tank and a 0.1 m four-blade impeller made in FreeCAD", "mesh": "snappyHexMesh"},
    {"solver": "interFoam",
     "geometry": ["geometry/tank.stl", "geometry/impeller.stl"],
     "stlPatches": {"tank": [{"name": "tankWalls", "type": "wall", "parts": ["side", "bottom"]},
                             {"name": "atmosphere", "type": "patch", "parts": ["top"]}],
                    "impeller": [{"name": "impeller", "type": "wall", "parts": ["impeller"]}]},
     "meshingMethod": "snappyHexMesh",
     "blockMesh": {"min": [-0.16, -0.16, -0.01], "max": [0.16, 0.16, 0.31], "cells": [54, 54, 54], "grading": [1, 1, 1],
                   "autosizePercent": 5, "patches": ["xMin", "xMax", "yMin", "yMax", "zMin", "zMax"]},
     "snappyHexMesh": {"surfaceLevelMin": 0, "surfaceLevelMax": 0, "extractFeatures": True, "featureAngle": 150, "featureLevel": 1,
                       "featureOpenEdges": False, "featureNonManifoldEdges": False, "cellsBetweenLevels": 2, "addLayers": False,
                       "processors": 8, "reconstruct": True, "location": [0.1013, 0.0117, 0.2013],
                       "patchMesh": {"impeller": {"refine": True, "levelMin": 1, "levelMax": 1, "layers": -1}}},
     "physics": physics(R, ["tankWalls", "atmosphere", "impeller"],
                        {"phases": ["water", "air"], "initialization": ["water"], "addons.phaseVolume": ["phaseVolumes"],
                         "addons.MRF": ["rotor"]}, v)})
print("written")

pragma Singleton
import QtQuick

// How the Physics tab words solvers.json's facets and tags
QtObject {
    readonly property var questions: ({
        domain: qsTr("What does the domain contain?"),
        compressibility: qsTr("Does the density change?"),
        speed: qsTr("How fast is the flow?"),
        time: qsTr("Steady, or changing in time?"),
        phases: qsTr("How many fluids?"),
        energy: qsTr("Is heat transfer part of the problem?"),
        gravity: qsTr("Does gravity act on the flow?"),
        regions: qsTr("One region, or coupled regions?")
    })
    // tag → [label, description]
    readonly property var tags: ({
        "fluid": [qsTr("Fluid"), qsTr("A liquid or gas flows")],
        "solid": [qsTr("Solid only"), qsTr("Heat conduction in a solid, with no flow")],
        "incompressible": [qsTr("Incompressible"), qsTr("Constant density: liquids, and gases well below Mach 0.3")],
        "compressible": [qsTr("Compressible"), qsTr("Density follows pressure and temperature")],
        "low-mach": [qsTr("Low speed"), qsTr("Flow driven by buoyancy or heat, far below Mach 0.3")],
        "subsonic": [qsTr("Subsonic"), qsTr("Up to about Mach 0.8")],
        "transonic": [qsTr("Transonic"), qsTr("Around Mach 1")],
        "supersonic": [qsTr("Supersonic"), qsTr("Above Mach 1, with shocks")],
        "steady": [qsTr("Steady state"), qsTr("The flow settles to a state that no longer changes")],
        "transient": [qsTr("Transient"), qsTr("Follow how the flow changes in time")],
        "single-phase": [qsTr("Single phase"), qsTr("One fluid")],
        "vof": [qsTr("Two phases, free surface"), qsTr("A liquid and a gas with a sharp interface (VoF)")],
        "vof-multi": [qsTr("Several immiscible phases"), qsTr("More than two fluids with sharp interfaces")],
        "drift-flux": [qsTr("Settling suspension"), qsTr("A dispersed phase slipping through a mixture")],
        "euler-euler": [qsTr("Dispersed multiphase"), qsTr("Bubbles, droplets, or particles as interpenetrating phases")],
        "isothermal": [qsTr("Isothermal"), qsTr("One temperature throughout: temperature is not solved for")],
        "heat-transfer": [qsTr("Heat transfer"), qsTr("Temperature varies and is solved for: heating, cooling, natural convection")],
        "no-gravity": [qsTr("No gravity"), qsTr("Gravity does not drive the flow")],
        "buoyant": [qsTr("Gravity"), qsTr("Buoyancy or a free surface under gravity")],
        "single-region": [qsTr("One region"), qsTr("One mesh, one material")],
        "multi-region": [qsTr("Coupled regions"), qsTr("Fluid and solid regions exchanging heat (conjugate heat transfer)")],
        "laminar": [qsTr("Laminar"), ""],
        "rans": [qsTr("RANS"), ""],
        "les": [qsTr("LES"), ""],
        "newtonian": [qsTr("Newtonian"), ""],
        "non-newtonian": [qsTr("Non-Newtonian"), ""]
    })
    function label(tag) { return tags[tag] ? tags[tag][0] : tag }
    function description(tag) { return tags[tag] ? tags[tag][1] : "" }

    readonly property var algorithms: ({
        "simple": qsTr("SIMPLE (steady)"),
        "piso": qsTr("PISO (transient)"),
        "pimple": qsTr("PIMPLE (transient)"),
        "density-based": qsTr("Density-based (central schemes)")
    })
    readonly property var turbulenceModels: ({
        "laminar": qsTr("Laminar (no turbulence model)"),
        "kEpsilon": qsTr("k-ε (RANS)"),
        "kOmegaSST": qsTr("k-ω SST (RANS)"),
        "SpalartAllmaras": qsTr("Spalart–Allmaras (RANS)"),
        "Smagorinsky": qsTr("Smagorinsky (LES)")
    })
}

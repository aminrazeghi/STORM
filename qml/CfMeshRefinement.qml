import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// cfMesh's refinement: patches and subsets, objects in the volume, and surface and
// edge files, each zone with a cell size or levels above the largest cell
ColumnLayout {
    id: root

    readonly property var settings: MeshWorkflow.cfMesh

    spacing: 8

    // Which patches there are to name, from the STLs cfMesh takes
    readonly property var patchNames: MeshWorkflow.cfMeshSurfaces.reduce(function(all, surface) {
        return all.concat(surface.patches || [])
    }, [])
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: root.patchNames.length === 0 ? Style.warningColor : Style.mutedText
        text: root.patchNames.length === 0
              ? qsTr("No patches yet: import an STL in the Geometry tab. Its solids become patches, or select its surfaces there and use Create Patch.")
              : qsTr("Patches to choose from: %1. More come from Create Patch in the Geometry tab.").arg(root.patchNames.join(", "))
    }
    SectionTitle { title: qsTr("Local refinement") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Patches or subsets of the geometry, by name. Each zone takes a cell size, or levels above the largest cell, and the thickness it reaches from the surface.")
    }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "localRefinement"
        items: root.settings.localRefinement
        nameLabel: qsTr("Patch")
        nameHint: qsTr("The patch to refine, as the mesh names it")
        addLabel: qsTr("Add local refinement")
        addMode: "pick"
        defaults: ({ cellSize: 0, additionalLevels: 1, refinementThickness: 0 })
        fields: [
            { key: "cellSize", label: qsTr("Cell size"), kind: "number", hint: qsTr("In metres. Give this or additional levels, not both") },
            { key: "additionalLevels", label: qsTr("Additional levels"), kind: "integer", hint: qsTr("Refinements relative to the largest cell") },
            { key: "refinementThickness", label: qsTr("Thickness"), kind: "number", hint: qsTr("How far from the surface the refinement reaches. 0 is off") }
        ]
    }

    SectionTitle { title: qsTr("Patch and subset cell sizes") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("The cell size on each patch or subset, the older form of the local refinement above.")
    }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "patchCellSize"
        items: root.settings.patchCellSize
        nameLabel: qsTr("Patch")
        addLabel: qsTr("Add patch cell size")
        defaults: ({ cellSize: 0.1 })
        fields: [
            { key: "cellSize", label: qsTr("Cell size"), kind: "number", hint: qsTr("In metres") }
        ]
    }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "subsetCellSize"
        items: root.settings.subsetCellSize
        nameLabel: qsTr("Subset")
        addLabel: qsTr("Add subset cell size")
        defaults: ({ cellSize: 0.1 })
        fields: [
            { key: "cellSize", label: qsTr("Cell size"), kind: "number", hint: qsTr("In metres") }
        ]
    }

    SectionTitle { title: qsTr("Object refinement") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Shapes inside the volume, refined to a cell size, or to levels above the largest cell.")
    }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "objectRefinements"
        items: root.settings.objectRefinements
        typeKey: "type"
        nameLabel: qsTr("Object")
        addLabel: qsTr("Add object refinement")
        defaults: ({ type: "sphere", cellSize: 0, additionalLevels: 1, refinementThickness: 0,
                     centre: [0, 0, 0], lengths: [1, 1, 1], p0: [0, 0, 0], p1: [0, 0, 1], radius: 1,
                     radius0: 1, radius1: 1, radius0Inner: 0, radius0Outer: 1, radius1Inner: 0, radius1Outer: 1 })
        fields: [
            { key: "type", label: qsTr("Shape"), kind: "choice", choices: root.settings.options.objectTypes },
            { key: "cellSize", label: qsTr("Cell size"), kind: "number", hint: qsTr("In metres. Give this or additional levels, not both") },
            { key: "additionalLevels", label: qsTr("Additional levels"), kind: "integer" },
            { key: "refinementThickness", label: qsTr("Thickness"), kind: "number", hint: qsTr("How far from the shape the refinement reaches. 0 is off") },
            { key: "centre", label: qsTr("Centre"), kind: "vector", types: ["box", "sphere"] },
            { key: "lengths", label: qsTr("Lengths"), kind: "vector", types: ["box"], hint: qsTr("Along x, y and z") },
            { key: "radius", label: qsTr("Radius"), kind: "number", types: ["sphere"] },
            { key: "p0", label: qsTr("Point 1"), kind: "vector", types: ["cone", "hollowCone", "line"] },
            { key: "p1", label: qsTr("Point 2"), kind: "vector", types: ["cone", "hollowCone", "line"] },
            { key: "radius0", label: qsTr("Radius at point 1"), kind: "number", types: ["cone"] },
            { key: "radius1", label: qsTr("Radius at point 2"), kind: "number", types: ["cone"] },
            { key: "radius0Inner", label: qsTr("Inner radius at point 1"), kind: "number", types: ["hollowCone"] },
            { key: "radius0Outer", label: qsTr("Outer radius at point 1"), kind: "number", types: ["hollowCone"] },
            { key: "radius1Inner", label: qsTr("Inner radius at point 2"), kind: "number", types: ["hollowCone"] },
            { key: "radius1Outer", label: qsTr("Outer radius at point 2"), kind: "number", types: ["hollowCone"] }
        ]
    }

    SectionTitle { title: qsTr("Surface refinement") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Refines where a surface file in constant/triSurface crosses the mesh.")
    }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "surfaceRefinements"
        items: root.settings.surfaceRefinements
        nameLabel: qsTr("Zone")
        addLabel: qsTr("Add surface refinement")
        defaults: ({ file: "", cellSize: 0, additionalLevels: 1, refinementThickness: 0 })
        fields: [
            { key: "file", label: qsTr("Surface file"), kind: "text", hint: qsTr("A file in constant/triSurface, such as refine.stl") },
            { key: "cellSize", label: qsTr("Cell size"), kind: "number" },
            { key: "additionalLevels", label: qsTr("Additional levels"), kind: "integer" },
            { key: "refinementThickness", label: qsTr("Thickness"), kind: "number" }
        ]
    }

    SectionTitle { title: qsTr("Edge refinement") }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Refines around edges in an edge file in constant/triSurface, such as one written by surfaceFeatureEdges.")
    }
    CfMeshEntryList {
        Layout.fillWidth: true
        path: "edgeRefinements"
        items: root.settings.edgeRefinements
        nameLabel: qsTr("Zone")
        addLabel: qsTr("Add edge refinement")
        defaults: ({ file: "", cellSize: 0, additionalLevels: 1, refinementThickness: 0 })
        fields: [
            { key: "file", label: qsTr("Edge file"), kind: "text", hint: qsTr("A file in constant/triSurface, such as edges.fms") },
            { key: "cellSize", label: qsTr("Cell size"), kind: "number" },
            { key: "additionalLevels", label: qsTr("Additional levels"), kind: "integer" },
            { key: "refinementThickness", label: qsTr("Thickness"), kind: "number" }
        ]
    }
}

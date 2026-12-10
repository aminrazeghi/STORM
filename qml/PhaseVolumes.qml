import QtQuick
import QtQuick.Layouts
import PhysicsSetup
import "."

// Volume of fluid: how much of each phase there is at the time shown, from the view's
// integral of each fraction over the cells (VtkResults' phaseVolumes). interFoam solves
// the first phase's fraction alone; the other phase is the rest of the domain.
ColumnLayout {
    id: root

    // {field, volume} for each fraction, the domain's volume, and the phases in order
    property var volumes: []
    property real domainVolume: 0
    property var phases: []

    readonly property var rows: {
        const list = []
        let known = 0
        for (const entry of volumes) {
            const name = entry.field.indexOf("alpha.") === 0 ? entry.field.substring(6) : entry.field
            list.push({ name: name, volume: entry.volume })
            known += entry.volume
        }
        // The phase without a fraction of its own: interFoam's second
        const unsolved = phases.filter(function(phase) { return !list.some(function(row) { return row.name === phase }) })
        if (unsolved.length === 1 && domainVolume > 0)
            list.push({ name: unsolved[0], volume: Math.max(0, domainVolume - known) })
        return list
    }
    function format(volume) {
        if (volume === 0)
            return "0 m³"
        if (Math.abs(volume) < 1e-6)
            return (volume * 1e9).toPrecision(4) + " mm³"
        if (Math.abs(volume) < 1e-3)
            return (volume * 1e6).toPrecision(4) + " cm³"
        if (Math.abs(volume) < 1)
            return (volume * 1e3).toPrecision(4) + " L"
        return volume.toPrecision(4) + " m³"
    }

    visible: rows.length > 0
    spacing: 2
    Text { text: qsTr("Phase volumes at this time"); color: Style.textColor; font.pixelSize: 11; font.bold: true }
    Repeater {
        model: root.rows
        RowLayout {
            required property var modelData
            Layout.fillWidth: true
            Text { Layout.fillWidth: true; text: modelData.name; color: Style.textColor; font.pixelSize: 11; elide: Text.ElideRight }
            Text { text: root.format(modelData.volume); color: Style.white; font.pixelSize: 11 }
            Text {
                Layout.preferredWidth: 52
                horizontalAlignment: Text.AlignRight
                text: root.domainVolume > 0 ? (100 * modelData.volume / root.domainVolume).toFixed(1) + " %" : ""
                color: Style.mutedText
                font.pixelSize: 11
            }
        }
    }
}

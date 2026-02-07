import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

Rectangle {
    color: Style.panelColor

    TreeView {
        id: treeView
        anchors.fill: parent
        anchors.margins: 5

        // The C++ model we exposed
        model: ProjectViewItemModel

        // Define which part of the model is the "selected" one
        // Using a property to track the current index
        property var currentModelIndex: null

        selectionModel: ItemSelectionModel {
            model: treeView.model
        }

        Component.onCompleted: {
            // Expand the first top-level item (e.g. "Setup") recursively so the tree is visible
            try {
                var firstIndex = model.index(0, 0);
                if (firstIndex) {
                    expandRecursively(firstIndex);
                }
            } catch (e) {
                // Ignore errors if model/index API differs
            }
        }

        delegate: TreeViewDelegate {
            id: treeDelegate

            // Indentation per depth level (mimicking the image)
            indentation: 20

            // Logic to handle selection color
            property bool isSelected: treeView.currentModelIndex === model.index

            background: Rectangle {
                color: isSelected ? "#3399ff" : "transparent" // The blue highlight color
                // The image shows the highlight spans the full width,
                // but the text is indented.
            }

            contentItem: RowLayout {
                spacing: 5

                // 1. The Arrow (Indicator)
                // TreeViewDelegate provides a 'current' (expanded/collapsed) state
                Item {
                    visible: treeDelegate.hasChildren
                    width: 20
                    height: 20

                    // Text {
                    //     anchors.centerIn: parent
                    //     text: treeDelegate.expanded ? "▼" : "▶"
                    //     color: isSelected ? "white" : "#444"
                    //     font.pixelSize: 10
                    // }

                    TapHandler {
                        onTapped: treeDelegate.toggleExpanded()
                    }
                }

                // Spacer for items with no children (to align icons)
                Item {
                    visible: !treeDelegate.hasChildren
                    width: 20
                    height: 20
                }

                // 2. The Icon
                // In a real app, use Image { source: model.iconPath }
                // Here we use a colored text character to simulate your icons
                // Text {
                //     text: getIconChar(model.display) // Helper function below
                //     font.family: "Material Icons" // Or standard font
                //     color: isSelected ? "white" : getIconColor(model.display)
                //     font.pixelSize: 16
                //     Layout.alignment: Qt.AlignVCenter
                // }
                Image {
                    source: model.decoration || " "

                    sourceSize.width: 20  // Optimize memory for small icons
                    sourceSize.height: 20
                    width: 40
                    height: 40

                    // Optional: keeps icons visible if the file is missing
                    fillMode: Image.PreserveAspectFit
                    Layout.alignment: Qt.AlignVCenter
                }

                // 3. The Text Label
                Text {
                    text: model.display
                    color: (Style.isDarkMode || isSelected) ? "white" : "black"
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                }
            }

            // Handle row selection
            TapHandler {
                onTapped: {
                    treeView.currentModelIndex = model.index;
                }
            }
        }
    }
}

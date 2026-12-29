import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Chooses which painting is shown, and says what its colors mean.
Pane {
    id: pane

    required property Viewport view

    // By the numbers of PaintLayer in core/view/paint_layer.h.
    readonly property list<string> names: [qsTr("Colors"), qsTr("Supports"), qsTr("Seam"), qsTr("Fuzzy skin")]
    readonly property list<string> hereTexts: ["", qsTr("Supported"), qsTr("Seam here"), qsTr("Fuzzy")]
    readonly property list<string> notHereTexts: ["", qsTr("Not supported"), qsTr("No seam"), ""]

    component Meaning: RowLayout {
        id: meaning

        required property color color
        required property string text

        spacing: 4
        visible: text !== ""

        Rectangle {
            Layout.preferredWidth: 12
            Layout.preferredHeight: 12
            color: meaning.color
            border.color: Qt.darker(meaning.color)
        }
        Label {
            text: meaning.text
        }
    }

    padding: 6

    background: Rectangle {
        color: pane.palette.window
        border.color: pane.palette.mid
        radius: 4
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 6

            Label {
                text: qsTr("Painting")
            }
            ComboBox {
                objectName: "paintLayerBox"
                implicitWidth: 120
                model: pane.view.paintLayers.map(layer => pane.names[layer])
                currentIndex: pane.view.paintLayers.indexOf(pane.view.paintLayer)
                onActivated: index => {
                    pane.view.paintLayer = pane.view.paintLayers[index];
                    currentIndex = Qt.binding(() => pane.view.paintLayers.indexOf(pane.view.paintLayer));
                }
                Accessible.name: qsTr("Painting")

                HelpTip {
                    text: qsTr("Chooses which painting of the file is shown.")
                    actionId: "view.next_painting"
                    isQuiet: parent.down
                }
            }
        }
        Meaning {
            objectName: "paintedHere"
            color: pane.view.paintedHereColor
            text: pane.hereTexts[pane.view.paintLayer]
        }
        Meaning {
            objectName: "paintedNotHere"
            color: pane.view.paintedNotHereColor
            text: pane.notHereTexts[pane.view.paintLayer]
        }
    }
}

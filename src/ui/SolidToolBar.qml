pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The choices for merging, subtracting, intersecting and splitting.
Pane {
    id: bar

    required property SolidTool tool

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus

    // From SolidTool::Mode.
    readonly property int subtractMode: 1
    readonly property int splitMode: 3

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    component PlaneField: RowLayout {
        id: planeField

        property alias text: label.text
        property alias unit: unitLabel.text
        property alias value: field.value
        property alias decimals: field.decimals
        property alias fieldName: field.objectName

        signal entered(double number)

        spacing: 4

        Label {
            id: label
        }
        NumberField {
            id: field

            name: label.text
            value: 0
            onEntered: number => planeField.entered(number)
            onEscaped: bar.escaped()
        }
        Label {
            id: unitLabel
        }
    }

    ColumnLayout {
        spacing: 8

        RowLayout {
            spacing: 8

            Label {
                objectName: "solidToolText"
                Layout.fillWidth: true
                Layout.maximumWidth: 460
                elide: Text.ElideRight
                font.bold: true
                textFormat: Text.PlainText
                text: {
                    const others = bar.tool.otherNames.join(", ");
                    switch (bar.tool.mode) {
                    case 0:
                        return qsTr("Merge %1 with %2").arg(bar.tool.baseName).arg(others);
                    case 1:
                        return qsTr("Cut %1 with %2").arg(bar.tool.baseName).arg(others);
                    case 2:
                        return qsTr("Keep what %1 shares with %2").arg(bar.tool.baseName).arg(others);
                    default:
                        return qsTr("Split along a plane");
                    }
                }
            }
            Button {
                objectName: "swapButton"
                visible: bar.tool.mode === bar.subtractMode
                text: qsTr("Swap")
                onClicked: bar.tool.swap()

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Cut the next selected object instead")
            }
            CheckBox {
                objectName: "keepsOthersBox"
                visible: bar.tool.mode === bar.subtractMode
                text: qsTr("Keep the cutters")
                checked: bar.tool.keepsOthers
                onToggled: bar.tool.keepsOthers = checked
            }
        }

        FocusScope {
            id: numbers

            implicitWidth: numberRow.implicitWidth
            implicitHeight: numberRow.implicitHeight
            visible: bar.tool.mode === bar.splitMode

            RowLayout {
                id: numberRow

                spacing: 12

                PlaneField {
                    text: qsTr("Position")
                    fieldName: "planePosition"
                    value: bar.tool.planePosition / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.planePosition = number * UserSettings.unitMillimeters
                }
                PlaneField {
                    text: qsTr("Lean back")
                    fieldName: "leanBack"
                    value: bar.tool.leanBack
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.leanBack = number
                }
                PlaneField {
                    text: qsTr("Lean right")
                    fieldName: "leanRight"
                    value: bar.tool.leanRight
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.leanRight = number
                }
            }
        }

        RowLayout {
            spacing: 8

            Label {
                visible: keptSideBox.visible
                text: qsTr("Keep")
            }
            ComboBox {
                id: keptSideBox

                objectName: "keptSideBox"
                visible: bar.tool.mode === bar.splitMode
                implicitWidth: 180
                // In the order of KeptSide in core/document/combine.h.
                model: [qsTr("Both sides"), qsTr("The arrow's side"), qsTr("The other side")]
                currentIndex: bar.tool.keptSide
                onActivated: index => bar.tool.keptSide = index
                Accessible.name: qsTr("Keep")
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: bar.tool.progress >= 0
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                objectName: "solidToolProblem"
                Layout.fillWidth: true
                Layout.maximumWidth: 420
                visible: bar.tool.progress < 0
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: bar.tool.problem || (bar.tool.losesPainting ? qsTr("Painting on what is cut or merged will be lost.") : "")
            }
            Button {
                objectName: "solidToolCancel"
                text: qsTr("Cancel")
                onClicked: bar.tool.cancel()
            }
            Button {
                objectName: "solidToolApply"
                text: qsTr("Apply")
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

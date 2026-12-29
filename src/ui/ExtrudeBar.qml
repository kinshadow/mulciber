import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// From which height objects go straight down to the plate, and what comes out.
Pane {
    id: bar

    required property ExtrudeTool tool

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Extrude Down")
                font.bold: true
            }
            Label {
                text: qsTr("From height")
            }
            Slider {
                objectName: "extrudeSlider"
                implicitWidth: 180
                focusPolicy: Qt.TabFocus
                from: bar.tool.lowest
                to: bar.tool.highest
                value: bar.tool.height
                onMoved: bar.tool.height = value
                Accessible.name: qsTr("Height")
            }
            FocusScope {
                id: numbers

                implicitWidth: field.implicitWidth
                implicitHeight: field.implicitHeight

                NumberField {
                    id: field

                    objectName: "extrudeHeight"
                    name: qsTr("Height")
                    value: bar.tool.height / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    onEntered: number => bar.tool.height = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
            Label {
                text: UserSettings.unitName
            }
        }

        RowLayout {
            spacing: 8

            ProgressBar {
                objectName: "extrudeProgress"
                Layout.preferredWidth: 120
                visible: bar.tool.isWorking
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                id: message

                objectName: "extrudeText"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    return bar.tool.isWorking ? qsTr("Extruding…") : bar.tool.summary;
                }
            }
            PushButton {
                objectName: "extrudeCancel"
                focusPolicy: Qt.TabFocus
                text: qsTr("Cancel")
                onClicked: bar.tool.isActive = false
            }
            PushButton {
                objectName: "extrudeApply"
                focusPolicy: Qt.TabFocus
                text: qsTr("Apply")
                need: message.text
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

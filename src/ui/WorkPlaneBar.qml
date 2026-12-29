import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where the work plane is.
Pane {
    id: bar

    required property WorkPlaneTool tool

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
        spacing: 8

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Work plane")
                font.bold: true
            }
            Label {
                objectName: "workPlaneHint"
                Layout.fillWidth: true
                Layout.minimumWidth: 260
                Layout.maximumWidth: 460
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: bar.tool.problem !== "" ? bar.tool.problem : bar.tool.hasPlane ? qsTr("New shapes go here. Click another face to move the plane.") : qsTr("Click a flat face to work on it.")
            }
        }

        FocusScope {
            id: numbers

            implicitWidth: numberGrid.implicitWidth
            implicitHeight: numberGrid.implicitHeight
            visible: bar.tool.hasPlane

            GridLayout {
                id: numberGrid

                columns: 4
                columnSpacing: 12
                rowSpacing: 4

                PlaneField {
                    text: qsTr("Height")
                    fieldName: "workPlaneHeight"
                    value: bar.tool.height / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.height = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    text: qsTr("Turn")
                    fieldName: "workPlaneTurn"
                    value: bar.tool.turn
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.turn = number
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    text: qsTr("Lean around X")
                    fieldName: "workPlaneLeanX"
                    value: bar.tool.leanX
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.leanX = number
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    text: qsTr("Around Y")
                    fieldName: "workPlaneLeanY"
                    value: bar.tool.leanY
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.leanY = number
                    onEscaped: bar.escaped()
                }
            }
        }

        RowLayout {
            spacing: 8

            PushButton {
                objectName: "workPlaneOnGround"
                focusPolicy: Qt.TabFocus
                text: qsTr("Start on the Ground")
                tip: qsTr("For a plane at any height and angle.")
                onClicked: bar.tool.startOnGround()
            }
            Item {
                Layout.fillWidth: true
            }
            PushButton {
                objectName: "workPlaneLeave"
                visible: bar.tool.hasPlane
                focusPolicy: Qt.TabFocus
                text: qsTr("Back to Ground")
                tip: qsTr("New shapes stand on the ground again.")
                onClicked: bar.tool.leavePlane()
            }
            PushButton {
                objectName: "workPlaneDone"
                focusPolicy: Qt.TabFocus
                text: bar.tool.hasPlane ? qsTr("Done") : qsTr("Close")
                highlighted: bar.tool.hasPlane
                onClicked: bar.tool.isActive = false
            }
        }
    }
}

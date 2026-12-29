import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How much of each object needs support.
Pane {
    id: bar

    required property OverhangTool tool
    // Of the areas in the view.
    required property color markColor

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
                text: qsTr("Overhangs")
                font.bold: true
            }
            Rectangle {
                implicitWidth: 12
                implicitHeight: 12
                radius: 2
                color: bar.markColor
            }
            FocusScope {
                id: numbers

                implicitWidth: angleField.implicitWidth
                implicitHeight: angleField.implicitHeight

                PlaneField {
                    id: angleField

                    text: qsTr("Flatter than")
                    fieldName: "overhangAngle"
                    value: UserSettings.overhangAngle
                    decimals: 1
                    unit: "°"
                    onEntered: number => UserSettings.overhangAngle = number
                    onEscaped: bar.escaped()
                }
            }
            Item {
                Layout.fillWidth: true
            }
            PushButton {
                objectName: "closeOverhangButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.tool.isActive = false
            }
        }

        Label {
            objectName: "overhangText"
            Layout.fillWidth: true
            Layout.preferredWidth: 380
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: bar.tool.isWorking ? qsTr("Checking…") : bar.tool.lines.length === 0 ? qsTr("Nothing needs supports.") : qsTr("0° is a flat ceiling, and 90° a wall. Bridges between two sides count too.")
        }

        LineList {
            objectName: "overhangList"
            Layout.fillWidth: true
            lines: bar.tool.lines
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where objects are thinner than a limit.
Pane {
    id: bar

    required property ThinWallTool tool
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
                text: qsTr("Thin walls")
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

                implicitWidth: limitField.implicitWidth
                implicitHeight: limitField.implicitHeight

                PlaneField {
                    id: limitField

                    text: qsTr("Thinner than")
                    fieldName: "thinWallLimit"
                    value: UserSettings.thinWall / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => UserSettings.thinWall = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
            Item {
                Layout.fillWidth: true
            }
            PushButton {
                objectName: "closeThinWallButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.tool.isActive = false
            }
        }

        Label {
            objectName: "thinWallText"
            Layout.fillWidth: true
            Layout.preferredWidth: 380
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: bar.tool.isWorking ? qsTr("Checking…") : bar.tool.lines.length === 0 ? qsTr("Nothing is thinner than that.") : qsTr("Measured straight through. Both sides of each place are marked.")
        }

        LineList {
            objectName: "thinWallList"
            Layout.fillWidth: true
            lines: bar.tool.lines
        }
    }
}

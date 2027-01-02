pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How far the surface of objects moves, and what comes out.
Pane {
    id: bar

    required property OffsetTool tool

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

    ButtonGroup {
        id: directions
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Grow or Shrink")
                font.bold: true
            }
            Repeater {
                model: [qsTr("Grow"), qsTr("Shrink")]

                ChoiceButton {
                    required property int index
                    required property string modelData

                    objectName: index === 0 ? "offsetGrow" : "offsetShrink"
                    focusPolicy: Qt.TabFocus
                    text: modelData
                    tip: [qsTr("The surface moves out, and holes get narrower."), qsTr("The surface moves in, and holes get wider.")][index]
                    checked: bar.tool.shrinks === (index === 1)
                    ButtonGroup.group: directions
                    onToggled: bar.tool.shrinks = index === 1
                }
            }
            FocusScope {
                id: numbers

                implicitWidth: field.implicitWidth
                implicitHeight: field.implicitHeight

                PlaneField {
                    id: field

                    text: qsTr("by")
                    fieldName: "offsetDistance"
                    value: bar.tool.distance / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.distance = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
        }

        RowLayout {
            spacing: 8

            ProgressBar {
                objectName: "offsetProgress"
                Layout.preferredWidth: 120
                visible: bar.tool.isWorking
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                id: message

                objectName: "offsetText"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    return bar.tool.isWorking ? qsTr("Working…") : bar.tool.summary;
                }
            }
            PushButton {
                objectName: "offsetCancel"
                focusPolicy: Qt.TabFocus
                text: qsTr("Cancel")
                onClicked: bar.tool.isActive = false
            }
            PushButton {
                objectName: "offsetApply"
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

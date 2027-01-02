pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What to click for measuring, and what was measured.
Pane {
    id: bar

    required property MeasureTool tool

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: movingRow.activeFocus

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
                text: qsTr("Measure")
                font.bold: true
            }
            ComboBox {
                objectName: "measureTargetBox"
                focusPolicy: Qt.TabFocus
                implicitWidth: 240
                // In the order of Target in measure_tool.h.
                model: [qsTr("Corners, edges, faces and holes"), qsTr("Points"), qsTr("Whole objects")]
                currentIndex: bar.tool.target
                onActivated: index => bar.tool.target = index
                Accessible.name: qsTr("What to click")
            }
            Label {
                objectName: "measureHint"
                Layout.fillWidth: true
                Layout.minimumWidth: 180
                text: {
                    if (bar.tool.isWorking)
                        return qsTr("Measuring…");
                    return [qsTr("Click the first one."), qsTr("Click the second one."), ""][bar.tool.things.length];
                }
            }
            PushButton {
                objectName: "measureKeepButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Keep")
                tip: qsTr("Keeps it in view as a dimension that follows the objects, and saves it in the file.")
                need: qsTr("Measure between two things first, or click an edge or a hole.")
                enabled: bar.tool.canKeep
                onClicked: bar.tool.keep()
            }
            PushButton {
                objectName: "measureClearButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Clear")
                tip: qsTr("Forgets what was clicked and starts again.")
                need: qsTr("Nothing was clicked yet.")
                enabled: bar.tool.things.length > 0
                onClicked: bar.tool.clear()
            }
            PushButton {
                objectName: "measureCloseButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.tool.isActive = false
            }
        }

        Repeater {
            model: bar.tool.things

            Label {
                required property string modelData

                Layout.fillWidth: true
                Layout.maximumWidth: 560
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: modelData
            }
        }

        Flow {
            // As wide as the rest, with more lines if it needs them.
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 16
            visible: bar.tool.names.length > 0

            Repeater {
                model: bar.tool.names

                Label {
                    required property int index
                    required property string modelData

                    textFormat: Text.PlainText
                    font.bold: index === 0
                    text: qsTr("%1: %2").arg(modelData).arg(bar.tool.values[index] ?? "")
                }
            }
        }

        FocusScope {
            id: movingRow

            implicitWidth: movingFields.implicitWidth
            implicitHeight: movingFields.implicitHeight
            visible: bar.tool.movingName !== ""

            RowLayout {
                id: movingFields

                spacing: 8

                Label {
                    objectName: "measureMovingName"
                    Layout.maximumWidth: 260
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: qsTr("Move “%1” to a distance of").arg(bar.tool.movingName)
                }
                PlaneField {
                    fieldName: "measureDistance"
                    value: bar.tool.movableDistance / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.moveTo(number * UserSettings.unitMillimeters)
                    onEscaped: bar.escaped()
                }
                PushButton {
                    objectName: "measureSwapButton"
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Move the Other")
                    tip: qsTr("A typed distance moves the other object.")
                    onClicked: bar.tool.swapMoving()
                }
            }
        }

        Label {
            objectName: "measureSelection"
            Layout.fillWidth: true
            Layout.maximumWidth: 560
            visible: text !== ""
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: bar.tool.selectionText
        }
    }
}

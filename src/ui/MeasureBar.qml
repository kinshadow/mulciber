pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What to click for measuring, and what was measured.
Pane {
    id: bar

    required property MeasureTool tool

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
            Button {
                objectName: "measureClearButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Clear")
                enabled: bar.tool.things.length > 0
                onClicked: bar.tool.clear()
            }
            Button {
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

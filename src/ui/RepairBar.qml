pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How far a repair is, and then what it did.
Pane {
    id: bar

    required property RepairTool tool

    // From RepairTool::State.
    readonly property bool isAsking: tool.state === 1
    readonly property bool isWorking: tool.state === 2

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 12

            Label {
                Layout.fillWidth: true
                Layout.maximumWidth: 300
                elide: Text.ElideRight
                font.bold: true
                textFormat: Text.PlainText
                text: qsTr("Repair %1").arg(bar.tool.subject)
            }
            Label {
                objectName: "repairStep"
                // So that the bar doesn't change its size with each step.
                Layout.preferredWidth: 280
                visible: bar.isWorking
                horizontalAlignment: Text.AlignRight
                text: bar.tool.step
            }
        }

        RowLayout {
            visible: bar.isWorking
            spacing: 12

            ProgressBar {
                objectName: "repairProgress"
                Layout.fillWidth: true
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                Layout.preferredWidth: 40
                horizontalAlignment: Text.AlignRight
                text: qsTr("%1%").arg(Math.floor(bar.tool.progress * 100))
            }
        }

        RowLayout {
            visible: bar.isWorking
            spacing: 24

            Label {
                text: bar.tool.faultsLeft
            }
            Label {
                text: bar.tool.memory
            }
        }

        Repeater {
            model: bar.tool.report

            Label {
                required property string modelData

                Layout.fillWidth: true
                Layout.maximumWidth: 480
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: modelData
            }
        }

        RowLayout {
            spacing: 8

            CheckBox {
                objectName: "showRepairsBox"
                visible: bar.isWorking
                focusPolicy: Qt.TabFocus
                text: qsTr("Show on the model")
                checked: UserSettings.showRepairs
                onToggled: UserSettings.showRepairs = checked
            }
            Item {
                Layout.fillWidth: true
            }
            Button {
                objectName: "repairGoOn"
                visible: bar.isAsking
                focusPolicy: Qt.TabFocus
                text: qsTr("Repair Anyway")
                onClicked: bar.tool.goOn()
            }
            Button {
                objectName: "repairUndo"
                visible: bar.tool.canUndo
                focusPolicy: Qt.TabFocus
                text: qsTr("Undo")
                onClicked: bar.tool.undo()
            }
            Button {
                objectName: "repairCancel"
                focusPolicy: Qt.TabFocus
                text: bar.isWorking || bar.isAsking ? qsTr("Cancel") : qsTr("Close")
                onClicked: bar.tool.cancel()
            }
        }
    }
}

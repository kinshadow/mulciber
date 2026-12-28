import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How thick the walls of a hollow object are, and its drain holes.
Pane {
    id: bar

    required property HollowTool tool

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
                text: qsTr("Hollow")
                font.bold: true
            }
            FocusScope {
                id: numbers

                implicitWidth: fields.implicitWidth
                implicitHeight: fields.implicitHeight

                RowLayout {
                    id: fields

                    spacing: 12

                    PlaneField {
                        text: qsTr("Wall")
                        fieldName: "hollowWall"
                        value: bar.tool.wall / UserSettings.unitMillimeters
                        decimals: UserSettings.unitDecimals
                        unit: UserSettings.unitName
                        onEntered: number => bar.tool.wall = number * UserSettings.unitMillimeters
                        onEscaped: bar.escaped()
                    }
                    PlaneField {
                        text: qsTr("Drain width")
                        fieldName: "hollowDrainWidth"
                        value: bar.tool.drainWidth / UserSettings.unitMillimeters
                        decimals: UserSettings.unitDecimals
                        unit: UserSettings.unitName
                        onEntered: number => bar.tool.drainWidth = number * UserSettings.unitMillimeters
                        onEscaped: bar.escaped()
                    }
                }
            }
            Button {
                objectName: "hollowDrainBottom"
                focusPolicy: Qt.TabFocus
                text: qsTr("Drain at Bottom")
                enabled: bar.tool.canDrain
                onClicked: bar.tool.addDrainAtBottom()
            }
            Button {
                objectName: "hollowRemoveDrain"
                focusPolicy: Qt.TabFocus
                text: qsTr("Remove Last (%1)").arg(bar.tool.drainCount)
                enabled: bar.tool.drainCount > 0
                onClicked: bar.tool.removeLastDrain()
            }
        }

        RowLayout {
            spacing: 8

            ProgressBar {
                objectName: "hollowProgress"
                Layout.preferredWidth: 120
                visible: bar.tool.isWorking
                indeterminate: bar.tool.canDrain
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                objectName: "hollowText"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    if (!bar.tool.canDrain)
                        return qsTr("Finding the space inside…");
                    return qsTr("%1 Click the object to add drain holes. X-Ray and Section View show the inside.").arg(bar.tool.summary);
                }
            }
            Button {
                objectName: "hollowCancel"
                focusPolicy: Qt.TabFocus
                text: qsTr("Cancel")
                onClicked: bar.tool.isActive = false
            }
            Button {
                objectName: "hollowApply"
                focusPolicy: Qt.TabFocus
                text: qsTr("Apply")
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

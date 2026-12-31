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

    // The user wants to see where the shape changed most.
    signal changePlaceChosen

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
            spacing: 12

            Label {
                Layout.fillWidth: true
                Layout.maximumWidth: 300
                elide: Text.ElideRight
                font.bold: true
                textFormat: Text.PlainText
                text: qsTr("%1: %2").arg(bar.tool.title).arg(bar.tool.subject)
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
            visible: bar.tool.canUndo
            spacing: 8

            Label {
                text: qsTr("Show")
            }
            ComboBox {
                id: shownBox

                objectName: "repairShownBox"
                Layout.preferredWidth: 190
                focusPolicy: Qt.TabFocus
                // In the order of RepairTool.Shown.
                model: [qsTr("Result"), qsTr("Result and original"), qsTr("Original")]
                currentIndex: bar.tool.shown
                Accessible.name: qsTr("Show")
                onActivated: index => {
                    bar.tool.shown = index;
                    currentIndex = Qt.binding(() => bar.tool.shown);
                }
            }
            Label {
                objectName: "repairChange"
                Layout.fillWidth: true
                Layout.maximumWidth: 300
                visible: text !== ""
                wrapMode: Text.Wrap
                text: bar.tool.change
            }
            PushButton {
                objectName: "repairChangePlace"
                visible: bar.tool.shown !== RepairTool.Result && bar.tool.hasChangePlace
                focusPolicy: Qt.TabFocus
                text: qsTr("Zoom There")
                tip: qsTr("Moves the view to where the shape changed most.")
                onClicked: bar.changePlaceChosen()
            }
        }

        Label {
            objectName: "repairLegend"
            Layout.fillWidth: true
            Layout.maximumWidth: 480
            visible: bar.tool.shown === RepairTool.Both
            wrapMode: Text.Wrap
            text: qsTr("What is gone is see-through, and what is new or changed is outlined.")
        }

        FocusScope {
            id: numbers

            visible: bar.tool.canRebuild
            implicitWidth: fields.implicitWidth
            implicitHeight: fields.implicitHeight

            RowLayout {
                id: fields

                spacing: 12

                PlaneField {
                    text: qsTr("Precision")
                    fieldName: "rebuildPrecision"
                    value: bar.tool.rebuildPrecision / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.rebuildPrecision = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
                PushButton {
                    objectName: "rebuildAutomatic"
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Automatic")
                    tip: qsTr("Goes back to the precision that fits the size of the object.")
                    onClicked: bar.tool.rebuildPrecision = 0
                }
                PlaneField {
                    text: qsTr("Close gaps up to")
                    fieldName: "rebuildGap"
                    value: bar.tool.rebuildGap / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.rebuildGap = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
        }
        Label {
            objectName: "rebuildNote"
            Layout.fillWidth: true
            Layout.maximumWidth: 480
            visible: bar.tool.canRebuild
            wrapMode: Text.Wrap
            text: bar.tool.rebuildNote
        }

        RowLayout {
            spacing: 8

            TickBox {
                objectName: "showRepairsBox"
                visible: bar.isWorking
                focusPolicy: Qt.TabFocus
                text: qsTr("Show on the model")
                tip: qsTr("Colors what the repair is changing.")
                checked: UserSettings.showRepairs
                onToggled: UserSettings.showRepairs = checked
            }
            Item {
                Layout.fillWidth: true
            }
            PushButton {
                objectName: "repairGoOn"
                visible: bar.isAsking
                focusPolicy: Qt.TabFocus
                text: qsTr("Repair Anyway")
                tip: qsTr("Goes on although the memory may not be enough.")
                onClicked: bar.tool.goOn()
            }
            PushButton {
                objectName: "repairStopHere"
                visible: bar.isWorking && bar.tool.hasSteps
                enabled: bar.tool.canStopHere
                focusPolicy: Qt.TabFocus
                text: qsTr("Stop Here")
                tip: qsTr("Ends the repair, and keeps the steps that are finished.")
                need: qsTr("No finished step has changed anything yet.")
                onClicked: bar.tool.stopHere()
            }
            PushButton {
                objectName: "repairRebuild"
                visible: bar.tool.canRebuild
                focusPolicy: Qt.TabFocus
                text: bar.tool.isRebuilt ? qsTr("Rebuild Again") : qsTr("Rebuild")
                tip: bar.tool.isRebuilt ? qsTr("Takes the last rebuild back, and makes another one with these values.") : qsTr("Makes a new closed surface around what still has faults.")
                onClicked: bar.tool.rebuild()
            }
            PushButton {
                objectName: "repairUndo"
                visible: bar.tool.canUndo
                focusPolicy: Qt.TabFocus
                text: qsTr("Undo")
                tip: qsTr("Takes the repair back.")
                onClicked: bar.tool.undo()
            }
            PushButton {
                objectName: "repairCancel"
                focusPolicy: Qt.TabFocus
                text: bar.isWorking || bar.isAsking ? qsTr("Cancel") : qsTr("Close")
                tip: bar.isWorking ? qsTr("Ends the repair, and leaves everything as it was.") : ""
                onClicked: bar.tool.cancel()
            }
        }
    }
}

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Changes the colors to choose from: the user's own list, or those of a project's filaments. Changes
// take effect at once.
Dialog {
    id: dialog

    required property ColorTool tool

    readonly property bool hasOpenDialog: colorDialog.visible
    // A number in the tool's colors, from 1.
    property int chosen: 1

    anchors.centerIn: Overlay.overlay
    width: 460
    modal: true
    title: tool.isFree ? qsTr("Edit Colors") : qsTr("Filament Colors")
    standardButtons: Dialog.Close
    onAboutToShow: chosen = Math.max(1, Math.min(tool.current, list.count - 1))

    ColorDialog {
        id: colorDialog

        property bool isNew: false

        title: qsTr("Choose a Color")
        onAccepted: {
            if (isNew) {
                dialog.chosen = dialog.tool.addColor(selectedColor);
            } else {
                dialog.tool.changeColor(dialog.chosen, selectedColor);
            }
        }
    }

    Connections {
        target: dialog.tool

        function onColorsChanged(): void {
            dialog.chosen = Math.max(1, Math.min(dialog.chosen, dialog.tool.colors.length - 1));
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: dialog.tool.isFree ? qsTr("These are the colors to choose from. They are kept for all documents. Objects that have a color keep it.") : qsTr("Everything that uses a filament changes with it. Only colors can be changed here: filaments are added and removed in Bambu Studio, with their print settings.")
        }
        Flow {
            Layout.fillWidth: true
            spacing: 4

            Repeater {
                id: list

                model: dialog.tool.colors

                ColorSwatch {
                    required property int index
                    required property colorItem modelData

                    objectName: `listColor${index}`
                    visible: index > 0
                    name: modelData.name
                    color: modelData.color
                    number: dialog.tool.isFree ? 0 : index
                    isCurrent: index === dialog.chosen
                    onClicked: dialog.chosen = index
                    onDoubleClicked: changeButton.clicked()
                }
            }
        }
        RowLayout {
            spacing: 8

            PushButton {
                id: changeButton

                objectName: "changeColor"
                focusPolicy: Qt.TabFocus
                text: qsTr("Change…")
                tip: qsTr("Replaces the marked color with another one.")
                onClicked: {
                    colorDialog.isNew = false;
                    colorDialog.selectedColor = dialog.tool.colors[dialog.chosen].color;
                    colorDialog.open();
                }
            }
            PushButton {
                objectName: "addColor"
                visible: dialog.tool.isFree
                enabled: dialog.tool.canAdd
                focusPolicy: Qt.TabFocus
                text: qsTr("Add…")
                tip: qsTr("Adds a color to the end of the list.")
                need: qsTr("The list is full.")
                onClicked: {
                    colorDialog.isNew = true;
                    colorDialog.open();
                }
            }
            PushButton {
                objectName: "removeColor"
                visible: dialog.tool.isFree
                enabled: dialog.tool.canRemove
                focusPolicy: Qt.TabFocus
                text: qsTr("Remove")
                tip: qsTr("Takes the marked color out of the list.")
                need: qsTr("One color has to stay.")
                onClicked: dialog.tool.removeColor(dialog.chosen)
            }
        }
        Label {
            Layout.topMargin: 4
            text: qsTr("Reset to")
            font.bold: true
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8

            PushButton {
                objectName: "restoreColors"
                visible: !dialog.tool.isFree
                enabled: dialog.tool.canRestore
                focusPolicy: Qt.TabFocus
                text: qsTr("As in the File")
                tip: qsTr("Goes back to the colors that were opened or saved last.")
                need: qsTr("They are the same as in the file.")
                onClicked: dialog.tool.restoreColors()
            }
            Repeater {
                model: dialog.tool.presets

                PushButton {
                    required property int index
                    required property string modelData

                    objectName: `preset${index}`
                    focusPolicy: Qt.TabFocus
                    text: modelData
                    tip: dialog.tool.isFree ? qsTr("Replaces the list with these colors.") : qsTr("Gives these colors to the filaments.")
                    onClicked: dialog.tool.usePreset(index)
                }
            }
        }
    }
}

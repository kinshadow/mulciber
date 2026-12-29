pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Every action with its inputs, which can be changed. Changes take effect at once.
ColumnLayout {
    id: page

    required property ProfileDialog profileDialog

    // Shows a sample to try the controls on.
    property bool isTrying: false

    // What the last reset didn't do, or empty.
    property string message

    spacing: 8

    ControlsModel {
        id: controlsModel
    }

    Connections {
        target: controlsModel

        function onSearchChanged() {
            page.message = "";
        }
    }

    InputDialog {
        id: inputDialog

        objectName: "inputDialog"
        table: controlsModel
        onChosen: input => {
            page.message = "";
            if (isSearch)
                controlsModel.searchedInput = input;
            else
                controlsModel.add(action, input);
        }
    }

    ResetControlsDialog {
        id: resetDialog

        objectName: "resetControlsDialog"
        onReset: {
            page.message = "";
            controlsModel.resetAll();
            close();
        }
    }

    PresetDialog {
        id: presetDialog

        objectName: "presetDialog"
        table: controlsModel
        onSaveAsked: page.profileDialog.chooseControlsExport()
    }

    RowLayout {
        spacing: 8

        Label {
            objectName: "presetLabel"
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: controlsModel.preset >= 0 ? qsTr("Preset: %1").arg(controlsModel.presets[controlsModel.preset].name) : qsTr("Your own controls")
        }
        PushButton {
            objectName: "tryOutButton"
            text: page.isTrying ? qsTr("Stop Trying") : qsTr("Try Out")
            tip: qsTr("Shows a sample where keys and movements say what they do.")
            onClicked: page.isTrying = !page.isTrying
        }
        PushButton {
            objectName: "presetButton"
            text: qsTr("Start from a Preset…")
            tip: qsTr("Uses controls like those of another program.")
            onClicked: {
                page.message = "";
                presetDialog.open();
            }
        }
        PushButton {
            objectName: "saveControlsButton"
            text: qsTr("Save…")
            tip: qsTr("Saves these controls as a file, for another computer or person.")
            onClicked: page.profileDialog.chooseControlsExport()
        }
        PushButton {
            objectName: "loadControlsButton"
            text: qsTr("Load…")
            tip: qsTr("Uses the controls from a file. Shows first what would change.")
            onClicked: page.profileDialog.chooseControlsImport()
        }
    }
    RowLayout {
        spacing: 8

        TextField {
            objectName: "controlsSearch"
            Layout.fillWidth: true
            selectByMouse: true
            placeholderText: qsTr("Search for an action or an input")
            text: controlsModel.search
            onTextEdited: {
                controlsModel.searchedInput = "";
                controlsModel.search = text;
            }
            Accessible.name: placeholderText
        }
        PushButton {
            objectName: "findInputButton"
            text: qsTr("Find by Input…")
            tip: qsTr("Press a key or move the mouse to see what it does.")
            onClicked: {
                controlsModel.search = "";
                controlsModel.searchedInput = "";
                inputDialog.ask("");
            }
        }
        PushButton {
            objectName: "resetAllButton"
            text: qsTr("Reset All…")
            tip: qsTr("Goes back to the usual inputs of all actions.")
            need: qsTr("All of them are the usual ones.")
            enabled: controlsModel.hasChanges
            onClicked: resetDialog.open()
        }
    }
    RowLayout {
        visible: controlsModel.searchedInput !== ""
        spacing: 8

        Label {
            objectName: "searchedInputLabel"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: controlsModel.count > 0 ? qsTr("%1 does this:").arg(controlsModel.textOf(controlsModel.searchedInput)) : qsTr("%1 does nothing yet.").arg(controlsModel.textOf(controlsModel.searchedInput))
        }
        PushButton {
            text: qsTr("Show All")
            tip: qsTr("Shows all actions again.")
            onClicked: controlsModel.searchedInput = ""
        }
    }
    Label {
        objectName: "controlsMessage"
        Layout.fillWidth: true
        visible: page.message !== ""
        wrapMode: Text.Wrap
        text: page.message
    }

    RowLayout {
        spacing: 12

        Frame {
            Layout.fillWidth: true
            Layout.fillHeight: true
            padding: 1

            ListView {
                id: list

                objectName: "controlsList"
                anchors.fill: parent
                clip: true
                model: controlsModel
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    id: scrollBar
                }

                section.property: "group"
                section.delegate: Rectangle {
                    id: header

                    required property string section

                    width: ListView.view.width
                    height: groupRow.implicitHeight + 4
                    color: palette.midlight

                    RowLayout {
                        id: groupRow

                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: scrollBar.width + 4

                        Label {
                            Layout.fillWidth: true
                            font.bold: true
                            text: header.section
                        }
                        ActionButton {
                            text: qsTr("Reset Group")
                            tip: qsTr("Goes back to the usual inputs of this group.")
                            onClicked: page.message = controlsModel.resetGroup(header.section)
                            Accessible.name: qsTr("Reset the group “%1”").arg(header.section)
                        }
                    }
                }

                delegate: Item {
                    id: row

                    required property string action
                    required property string name
                    required property var inputs
                    required property bool isChanged

                    objectName: "controls " + action
                    width: ListView.view.width
                    height: Math.max(rowLayout.implicitHeight, 28) + 6

                    RowLayout {
                        id: rowLayout

                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 16
                        anchors.rightMargin: scrollBar.width + 4
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        Label {
                            Layout.preferredWidth: 220
                            wrapMode: Text.Wrap
                            font.italic: row.isChanged
                            text: row.name
                            Accessible.name: row.isChanged ? qsTr("%1, changed").arg(row.name) : row.name
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 4

                            Repeater {
                                model: row.inputs

                                PushButton {
                                    id: chip

                                    required property var modelData

                                    objectName: "input " + row.action + " " + modelData.input
                                    padding: 4
                                    leftPadding: 8
                                    rightPadding: 8
                                    text: qsTr("%1  ×").arg(modelData.text)
                                    tip: qsTr("Removes this input.")
                                    onClicked: controlsModel.remove(row.action, modelData.input)
                                    Accessible.name: qsTr("Remove %1 from “%2”").arg(modelData.text).arg(row.name)
                                }
                            }
                            Label {
                                visible: row.inputs.length === 0
                                opacity: 0.7
                                height: 26
                                verticalAlignment: Text.AlignVCenter
                                text: qsTr("None")
                            }
                        }
                        ActionButton {
                            objectName: "reset " + row.action
                            visible: row.isChanged
                            text: qsTr("Reset")
                            tip: qsTr("Goes back to its usual inputs.")
                            onClicked: page.message = controlsModel.reset(row.action)
                            Accessible.name: qsTr("Reset “%1”").arg(row.name)
                        }
                        ActionButton {
                            objectName: "add " + row.action
                            text: qsTr("Add…")
                            tip: qsTr("Adds a key, a click or a movement that does this.")
                            onClicked: inputDialog.ask(row.action)
                            Accessible.name: qsTr("Add an input for “%1”").arg(row.name)
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: controlsModel.count === 0 && controlsModel.searchedInput === ""
                    text: qsTr("No action has this in its name or inputs")
                }
            }
        }
        Loader {
            Layout.preferredWidth: 340
            Layout.fillHeight: true
            active: page.isTrying
            visible: active
            sourceComponent: TryOutPane {
                table: controlsModel
            }
        }
    }
}

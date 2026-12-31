pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Runs repair scripts, and changes those of the user. Changes take effect at once.
Dialog {
    id: dialog

    required property DocumentModel document

    readonly property real unit: UserSettings.unitMillimeters

    // The user wants to run the chosen one, with this limit in MB, or 0 for none.
    signal scriptChosen(scripts: RepairScripts, memory: int)

    // What came of saving or adding a file.
    property string message: ""

    anchors.centerIn: Overlay.overlay
    width: 720
    height: Math.min(620, Overlay.overlay ? Overlay.overlay.height - 24 : 620)
    modal: true
    title: qsTr("Repair Scripts")
    standardButtons: Dialog.Close
    onOpened: {
        message = "";
        limitBox.checked = UserSettings.repairMemoryMib > 0;
        limitSize.value = UserSettings.repairMemoryMib > 0 ? UserSettings.repairMemoryMib : Math.min(4096, limitSize.to);
    }

    RepairScripts {
        id: scripts

        objectName: "repairScripts"
    }

    FileDialog {
        id: exportDialog

        title: qsTr("Save the Script to Share It")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "xml"
        nameFilters: [qsTr("Mulciber settings (*.xml)")]
        onAccepted: dialog.message = scripts.exportTo(selectedFile) ? qsTr("Saved. Others can add this file here, or import it in the settings.") : qsTr("The file can't be written.")
    }

    FileDialog {
        id: importDialog

        title: qsTr("Add Scripts from a File")
        nameFilters: [qsTr("Mulciber settings (*.xml)")]
        onAccepted: dialog.message = scripts.importFrom(selectedFile)
    }

    RowLayout {
        anchors.fill: parent
        spacing: 12

        ColumnLayout {
            Layout.preferredWidth: 190
            Layout.maximumWidth: 190
            Layout.fillHeight: true
            spacing: 6

            Frame {
                Layout.fillWidth: true
                Layout.fillHeight: true
                padding: 1

                ListView {
                    id: list

                    objectName: "scriptList"
                    anchors.fill: parent
                    clip: true
                    activeFocusOnTab: true
                    model: scripts.names
                    currentIndex: scripts.current
                    // Another list would otherwise forget it.
                    onModelChanged: currentIndex = Qt.binding(() => scripts.current)
                    Keys.onUpPressed: scripts.current = scripts.current - 1
                    Keys.onDownPressed: scripts.current = scripts.current + 1
                    ScrollBar.vertical: ScrollBar {}

                    delegate: ItemDelegate {
                        id: entry

                        required property int index
                        required property string modelData

                        width: ListView.view.width
                        highlighted: index === scripts.current
                        text: modelData
                        contentItem: Label {
                            text: entry.text
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: entry.highlighted ? entry.palette.highlightedText : entry.palette.windowText
                        }
                        background: Rectangle {
                            color: entry.highlighted ? entry.palette.highlight : entry.hovered ? entry.palette.midlight : "transparent"
                        }
                        onClicked: {
                            scripts.current = index;
                            list.forceActiveFocus();
                        }
                    }
                }
            }
            PushButton {
                objectName: "copyScriptButton"
                Layout.fillWidth: true
                text: qsTr("Copy")
                tip: qsTr("Makes a script of your own from this one, to change it.")
                onClicked: {
                    scripts.copy();
                    nameField.forceActiveFocus();
                    nameField.selectAll();
                }
            }
            PushButton {
                objectName: "removeScriptButton"
                Layout.fillWidth: true
                enabled: scripts.isOwn
                text: qsTr("Delete")
                tip: qsTr("Deletes this script of yours.")
                need: qsTr("Only your own scripts can be deleted.")
                onClicked: scripts.remove()
            }
            PushButton {
                objectName: "shareScriptButton"
                Layout.fillWidth: true
                text: qsTr("Save to File…")
                tip: qsTr("Writes this script to a file that others can use.")
                onClicked: exportDialog.open()
            }
            PushButton {
                objectName: "addScriptButton"
                Layout.fillWidth: true
                text: qsTr("Add from File…")
                tip: qsTr("Adds the scripts in a file to yours. Scripts only have steps from this list, and no program.")
                onClicked: importDialog.open()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            Label {
                Layout.fillWidth: true
                visible: !scripts.isOwn
                font.bold: true
                text: scripts.name
            }
            RowLayout {
                visible: scripts.isOwn
                spacing: 8

                Label {
                    text: qsTr("Name")
                }
                TextField {
                    id: nameField

                    objectName: "scriptNameField"
                    Layout.fillWidth: true
                    selectByMouse: true
                    maximumLength: 60
                    text: scripts.name
                    Accessible.name: qsTr("Name")
                    onEditingFinished: {
                        nameError.visible = !scripts.rename(text);
                        text = Qt.binding(() => scripts.name);
                    }
                }
            }
            Label {
                id: nameError

                objectName: "scriptNameError"
                Layout.fillWidth: true
                visible: false
                wrapMode: Text.Wrap
                text: qsTr("This name can't be used, since another script has it or it is empty.")
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: scripts.isOwn ? qsTr("The steps are done from the top to the bottom.") : qsTr("%1 To change it, make a copy.").arg(scripts.purpose)
            }

            Frame {
                Layout.fillWidth: true
                Layout.fillHeight: true
                padding: 1

                ScrollView {
                    id: scroll

                    anchors.fill: parent
                    contentWidth: availableWidth
                    clip: true

                    ColumnLayout {
                        width: scroll.availableWidth - 12
                        spacing: 2

                        Repeater {
                            id: stepList

                            // Only the number, so that a field stays while its step is changed.
                            model: scripts.steps.length

                            StepRow {}
                        }
                    }
                }
            }

            RowLayout {
                visible: scripts.isOwn
                spacing: 8

                ComboBox {
                    id: operationBox

                    objectName: "operationBox"
                    Layout.fillWidth: true
                    model: scripts.operations
                    Accessible.name: qsTr("Step to add")
                }
                PushButton {
                    objectName: "addStepButton"
                    text: qsTr("Add Step")
                    tip: qsTr("Adds this step at the end.")
                    onClicked: scripts.addStep(operationBox.currentIndex)
                }
            }
            RowLayout {
                spacing: 8

                TickBox {
                    id: limitBox

                    objectName: "scriptMemoryBox"
                    text: qsTr("Limit memory this time to about, in MB")
                    tip: qsTr("The repair stops and changes nothing if it needs more. The usual limit is in the settings.")
                }
                SpinBox {
                    id: limitSize

                    objectName: "scriptMemorySize"
                    enabled: limitBox.checked
                    editable: true
                    from: UserSettings.minimumRepairMemoryMib
                    to: UserSettings.maximumRepairMemoryMib
                    stepSize: 256
                    Accessible.name: limitBox.text
                }
            }
            RowLayout {
                spacing: 8

                Label {
                    objectName: "scriptMessage"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    text: dialog.message
                }
                PushButton {
                    objectName: "runScriptButton"
                    enabled: scripts.canRun && dialog.document.objectCount > 0
                    highlighted: true
                    text: dialog.document.selectedCount > 0 ? qsTr("Run on the Selection") : qsTr("Run on Everything")
                    tip: qsTr("Runs this script. You see its progress, and can undo it.")
                    need: scripts.canRun ? qsTr("Open or add an object first.") : qsTr("A step is missing in this version of Mulciber.")
                    onClicked: {
                        dialog.close();
                        dialog.scriptChosen(scripts, limitBox.checked ? limitSize.value : 0);
                    }
                }
            }
        }
    }

    component StepRow: ColumnLayout {
        id: step

        required property int index
        readonly property var about: scripts.steps[index] ?? ({
                "name": "",
                "note": "",
                "settings": []
            })

        objectName: "stepRow" + index
        Layout.fillWidth: true
        Layout.leftMargin: 8
        spacing: 2

        RowLayout {
            spacing: 2

            Label {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: qsTr("%1. %2").arg(step.index + 1).arg(step.about.name)
            }
            ActionButton {
                objectName: "stepUpButton"
                visible: scripts.isOwn
                enabled: step.index > 0
                implicitWidth: 28
                text: "↑"
                tip: qsTr("Does this step earlier.")
                need: qsTr("It is the first one.")
                Accessible.name: qsTr("Earlier")
                onClicked: scripts.moveStep(step.index, step.index - 1)
            }
            ActionButton {
                objectName: "stepDownButton"
                visible: scripts.isOwn
                enabled: step.index + 1 < scripts.steps.length
                implicitWidth: 28
                text: "↓"
                tip: qsTr("Does this step later.")
                need: qsTr("It is the last one.")
                Accessible.name: qsTr("Later")
                onClicked: scripts.moveStep(step.index, step.index + 1)
            }
            RowButton {
                objectName: "removeStepButton"
                visible: scripts.isOwn && scripts.steps.length > 1
                tip: qsTr("Remove this step")
                focusPolicy: Qt.TabFocus
                picture: RowPicture.Bin
                color: step.palette.windowText
                onClicked: scripts.removeStep(step.index)
            }
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            visible: text !== ""
            wrapMode: Text.Wrap
            font.italic: true
            text: step.about.note
        }
        Repeater {
            model: scripts.isOwn ? step.about.settings.length : 0

            RowLayout {
                id: setting

                required property int index
                readonly property var about: step.about.settings[index] ?? ({
                        "id": "",
                        "name": "",
                        "value": 0,
                        "isSwitch": false,
                        "isLength": false,
                        "isWhole": false
                    })
                readonly property real unit: about.isLength ? dialog.unit : 1

                Layout.leftMargin: 20
                spacing: 8

                TickBox {
                    objectName: "stepSwitch"
                    visible: setting.about.isSwitch
                    text: setting.about.name
                    checked: setting.about.value !== 0
                    onToggled: {
                        scripts.set(step.index, setting.about.id, checked ? 1 : 0);
                        checked = Qt.binding(() => setting.about.value !== 0);
                    }
                }
                Label {
                    visible: !setting.about.isSwitch
                    text: setting.about.name
                }
                NumberField {
                    objectName: "stepNumber"
                    visible: !setting.about.isSwitch
                    name: setting.about.name
                    value: setting.about.value / setting.unit
                    decimals: setting.about.isWhole ? 0 : setting.about.isLength && dialog.unit !== 1 ? 4 : 3
                    onEntered: number => {
                        scripts.set(step.index, setting.about.id, number * setting.unit);
                        Qt.callLater(show);
                    }
                }
                Label {
                    visible: setting.about.isLength
                    text: UserSettings.unitName
                }
            }
        }
    }
}

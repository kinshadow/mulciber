pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Chooses a set of controls to start from.
Dialog {
    id: dialog

    required property ControlsModel table
    property int chosen: 0

    signal saveAsked

    anchors.centerIn: Overlay.overlay
    width: 460
    modal: true
    focus: true
    title: qsTr("Start from a preset")
    onAboutToShow: chosen = Math.max(0, table.preset)
    onAccepted: table.usePreset(chosen)

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Every key, button and gesture gets what it means in the preset. All of them can be changed after that. Speeds and directions stay.")
        }
        Repeater {
            model: dialog.table.presets

            ColumnLayout {
                id: row

                required property var modelData
                required property int index

                spacing: 0

                ChoiceButton {
                    objectName: "preset" + row.index
                    text: row.modelData.name
                    checked: dialog.chosen === row.index
                    onClicked: dialog.chosen = row.index
                }
                Label {
                    Layout.fillWidth: true
                    leftPadding: 32
                    opacity: 0.8
                    wrapMode: Text.Wrap
                    text: row.modelData.about
                }
            }
        }
        RowLayout {
            visible: dialog.table.preset < 0
            spacing: 8

            Label {
                objectName: "ownControlsWarning"
                Layout.fillWidth: true
                font.bold: true
                wrapMode: Text.Wrap
                text: qsTr("This replaces your own changes.")
            }
            PushButton {
                text: qsTr("Save Them First…")
                tip: qsTr("Saves your controls as a file, which can be loaded again.")
                onClicked: dialog.saveAsked()
            }
        }
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "usePresetButton"
            text: qsTr("Use Preset")
            tip: qsTr("Replaces what all keys, buttons and gestures do.")
            need: qsTr("These are the controls that you have now.")
            enabled: dialog.chosen !== dialog.table.preset
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        PushButton {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}

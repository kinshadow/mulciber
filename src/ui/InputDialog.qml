pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Asks for an input, by doing it or from lists. Either for an action, or to find the action that has it.
Dialog {
    id: dialog

    required property ControlsModel table

    // Empty for finding.
    property string action
    property string input

    readonly property bool isSearch: action === ""
    readonly property bool isWhileHeld: dialog.table.isWhileHeld(action)
    readonly property string owner: input === "" ? "" : dialog.table.ownerOf(input, action)
    readonly property string problem: isSearch || input === "" ? "" : dialog.table.problemWith(action, input)
    readonly property bool isConflict: !isSearch && problem === "" && owner !== "" && owner !== action

    // An input was chosen, and may be taken from another action.
    signal chosen(string input)

    function ask(id: string) {
        action = id;
        input = "";
        wasRefused = false;
        choiceBox.currentIndex = -1;
        ctrlBox.checked = false;
        shiftBox.checked = false;
        altBox.checked = false;
        open();
    }

    function use(caught: string) {
        wasRefused = false;
        input = caught;
        if (isSearch) {
            chosen(caught);
            close();
        }
    }

    // Takes what the lists show.
    function useLists() {
        if (choiceBox.currentIndex < 0)
            return;
        const held = [ctrlBox, shiftBox, altBox].filter(box => box.checked).map(box => box.key + "+").join("");
        use(isWhileHeld ? choiceBox.currentValue : held + choiceBox.currentValue);
    }

    property bool wasRefused: false

    component HeldBox: TickBox {
        required property string key

        visible: !dialog.isWhileHeld
        onToggled: dialog.useLists()
    }

    anchors.centerIn: Overlay.overlay
    width: 460
    modal: true
    focus: true
    onOpened: catcher.forceActiveFocus()
    title: isSearch ? qsTr("Find an Action") : qsTr("New Input for “%1”").arg(dialog.table.nameOf(action))

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 110
            color: dialog.palette.base
            border.width: catcher.activeFocus ? 2 : 1
            border.color: catcher.activeFocus ? dialog.palette.highlight : dialog.palette.mid

            Label {
                anchors.fill: parent
                anchors.margins: 12
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                font.pixelSize: dialog.input === "" ? 14 : 22
                text: dialog.input !== "" ? dialog.table.textOf(dialog.input) : dialog.isWhileHeld ? qsTr("Press Ctrl, Shift or Alt") : qsTr("Press a key, or do it here with the mouse or the trackpad")
            }
            InputCatcher {
                id: catcher

                objectName: "inputCatcher"
                anchors.fill: parent
                catchesHeldKeys: dialog.isWhileHeld
                onCaught: input => dialog.use(input)
                onRefused: {
                    dialog.input = "";
                    dialog.wasRefused = true;
                }
                Accessible.role: Accessible.HotkeyField
                Accessible.name: qsTr("The new input")
                Accessible.description: dialog.input === "" ? "" : dialog.table.textOf(dialog.input)
            }
        }
        RowLayout {
            visible: !dialog.isSearch
            spacing: 8

            Label {
                text: qsTr("Or choose")
            }
            HeldBox {
                id: ctrlBox

                key: "Ctrl"
                text: Qt.platform.os === "osx" ? "⌘" : "Ctrl"
            }
            HeldBox {
                id: shiftBox

                key: "Shift"
                text: Qt.platform.os === "osx" ? "⇧" : "Shift"
            }
            HeldBox {
                id: altBox

                key: "Alt"
                text: Qt.platform.os === "osx" ? "⌥" : "Alt"
            }
            ComboBox {
                id: choiceBox

                objectName: "choiceBox"
                Layout.fillWidth: true
                model: dialog.isSearch ? [] : dialog.table.choicesFor(dialog.action)
                textRole: "text"
                valueRole: "input"
                onActivated: dialog.useLists()
                Accessible.name: qsTr("Key, button or gesture")
            }
        }
        Label {
            objectName: "inputMessage"
            Layout.fillWidth: true
            // Keeps the dialog as it is when there is something to say.
            Layout.minimumHeight: 2 * font.pixelSize * 1.4
            wrapMode: Text.Wrap
            text: {
                if (dialog.wasRefused)
                    return qsTr("This can't be used. With other keys, only Ctrl, Shift and Alt can be held.").replace("Ctrl", ctrlBox.text).replace("Shift", shiftBox.text).replace("Alt", altBox.text);
                if (dialog.problem !== "")
                    return dialog.problem;
                if (dialog.isConflict)
                    return qsTr("%1 is used by “%2”. Replacing takes it from there.").arg(dialog.table.textOf(dialog.input)).arg(dialog.table.nameOf(dialog.owner));
                if (!dialog.isSearch && dialog.input !== "" && dialog.owner === dialog.action)
                    return qsTr("It already has this.");
                return "";
            }
        }
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "useInputButton"
            visible: !dialog.isSearch
            text: dialog.isConflict ? qsTr("Replace") : qsTr("Add")
            need: dialog.problem !== "" ? dialog.problem : dialog.input === "" ? qsTr("Press or choose an input first.") : qsTr("It does this already.")
            enabled: dialog.input !== "" && dialog.problem === "" && dialog.owner !== dialog.action
            onClicked: {
                dialog.chosen(dialog.input);
                dialog.close();
            }
        }
        PushButton {
            text: qsTr("Cancel")
            onClicked: dialog.close()
        }
    }
}

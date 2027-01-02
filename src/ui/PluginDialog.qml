import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Asks before a plugin is installed or removed. Nothing in the plugin has run until then.
Dialog {
    id: dialog

    // What to remove, or empty if this is about installing.
    property string idToRemove
    property string nameToRemove
    readonly property bool isRemoval: idToRemove !== ""

    // Only one window asks and tells.
    property bool isCurrent: true

    signal failed(message: string)
    signal installed(name: string)
    signal turnedOff(name: string)

    function choose() {
        fileDialog.open();
    }

    function askToRemove(id: string, name: string) {
        idToRemove = id;
        nameToRemove = name;
        open();
    }

    readonly property var offered: Plugins.offered
    readonly property string earlierVersion: offered.earlierVersion ?? ""

    anchors.centerIn: Overlay.overlay
    width: 520
    modal: true
    title: isRemoval ? qsTr("Remove “%1”?").arg(nameToRemove) : earlierVersion !== "" ? qsTr("Replace version %1 of this plugin?").arg(earlierVersion) : qsTr("Install this plugin?")
    onAccepted: {
        if (isRemoval)
            Plugins.remove(idToRemove);
        else
            Plugins.install();
    }
    onRejected: {
        if (!isRemoval)
            Plugins.refuse();
    }

    Connections {
        target: Plugins
        enabled: dialog.isCurrent

        function onOffer() {
            dialog.idToRemove = "";
            dialog.open();
        }
        function onFailed(message: string) {
            dialog.failed(message);
        }
        function onInstalled(name: string) {
            dialog.installed(name);
        }
        function onTurnedOff(name: string) {
            dialog.turnedOff(name);
        }
    }

    FileDialog {
        id: fileDialog

        title: qsTr("Install a plugin")
        nameFilters: [qsTr("Plugins of Mulciber (*.mulciberplugin)")]
        onAccepted: Plugins.lookAt(selectedFile)
    }

    component Fact: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            Layout.fillWidth: true
            visible: dialog.isRemoval
            wrapMode: Text.Wrap
            text: qsTr("Files that only it can open can't be opened any more.")
        }
        GridLayout {
            objectName: "pluginFacts"
            Layout.fillWidth: true
            visible: !dialog.isRemoval
            columns: 2
            columnSpacing: 16

            Label {
                text: qsTr("Name")
            }
            Fact {
                font.bold: true
                text: dialog.offered.name ?? ""
            }
            Label {
                text: qsTr("Version")
            }
            Fact {
                text: dialog.offered.version || qsTr("unknown")
            }
            Label {
                text: qsTr("Author")
            }
            Fact {
                text: dialog.offered.author || qsTr("unknown")
            }
            Label {
                text: qsTr("License")
            }
            Fact {
                text: dialog.offered.license || qsTr("unknown")
            }
            Label {
                text: qsTr("Does")
            }
            Fact {
                text: dialog.offered.abilities || qsTr("unknown")
            }
        }
        Label {
            objectName: "pluginWarning"
            Layout.fillWidth: true
            visible: !dialog.isRemoval
            font.bold: true
            wrapMode: Text.Wrap
            text: qsTr("A plugin is a program. It can do everything that you can: read, change and delete your files, and use the network. Nobody has checked this one, or whether its author is who it says. Install it only if you trust where you got it.")
        }
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "confirmPluginButton"
            text: dialog.isRemoval ? qsTr("Remove") : dialog.earlierVersion !== "" ? qsTr("Replace") : qsTr("Install")
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        PushButton {
            objectName: "refusePluginButton"
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Exports, imports and resets settings. Shows first what would change.
Dialog {
    id: dialog

    signal failed(string message)

    function chooseExport() {
        transfer.startExport();
        open();
    }

    function chooseImport() {
        importDialog.open();
    }

    function chooseControlsExport() {
        transfer.startControlsExport();
        exportDialog.open();
    }

    function chooseControlsImport() {
        controlsImportDialog.open();
    }

    function importControlsFrom(file: url) {
        if (transfer.startControlsImport(file))
            open();
    }

    function chooseReset() {
        transfer.startReset();
        open();
    }

    function isProfile(file: url): bool {
        return transfer.isProfile(file);
    }

    function importFrom(file: url) {
        if (transfer.startImport(file))
            open();
    }

    anchors.centerIn: Overlay.overlay
    width: 620
    modal: true
    focus: true
    title: transfer.mode === ProfileTransfer.Exporting ? qsTr("Export settings") : transfer.mode === ProfileTransfer.Resetting ? qsTr("Reset settings") : qsTr("Import settings from “%1”").arg(transfer.fileName)
    onAccepted: {
        if (transfer.mode === ProfileTransfer.Exporting)
            exportDialog.open();
        else
            transfer.finish();
    }

    ProfileTransfer {
        id: transfer

        objectName: "profileTransfer"
        onFailed: message => dialog.failed(message)
    }

    FileDialog {
        id: importDialog

        title: qsTr("Import settings")
        nameFilters: [qsTr("Settings (*.xml)")]
        onAccepted: dialog.importFrom(selectedFile)
    }

    FileDialog {
        id: controlsImportDialog

        title: qsTr("Load controls")
        nameFilters: [qsTr("Settings (*.xml)")]
        onAccepted: dialog.importControlsFrom(selectedFile)
    }

    FileDialog {
        id: exportDialog

        title: qsTr("Export settings")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("Settings (*.xml)")]
        defaultSuffix: "xml"
        onAccepted: transfer.exportTo(selectedFile)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: transfer.mode === ProfileTransfer.Exporting ? qsTr("Choose what goes in the file.") : transfer.mode === ProfileTransfer.Resetting ? qsTr("Choose what gets its defaults again.") : qsTr("Choose what to import. Below each group is what would change.")
        }
        Flickable {
            id: flickable

            objectName: "sectionList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 360)
            contentHeight: groups.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            // Always there if something is below, since that may be a warning.
            ScrollBar.vertical: ScrollBar {
                policy: flickable.contentHeight > flickable.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            }

            Column {
                id: groups

                width: flickable.width - 16
                spacing: 8

                Repeater {
                    model: transfer.sections
                    delegate: Column {
                        id: section

                        required property var modelData

                        width: groups.width
                        spacing: 2

                        TickBox {
                            objectName: "sectionBox" + section.modelData.id
                            text: section.modelData.name
                            checked: section.modelData.isChosen
                            need: qsTr("Nothing here would change.")
                            enabled: transfer.mode === ProfileTransfer.Exporting || section.modelData.changes.length > 0
                            onToggled: transfer.choose(section.modelData.id, checked)
                        }
                        Label {
                            width: parent.width
                            leftPadding: 32
                            visible: transfer.mode !== ProfileTransfer.Exporting
                            opacity: 0.8
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            text: section.modelData.changes.length > 0 ? section.modelData.changes.join("\n") : qsTr("Nothing would change")
                        }
                        Label {
                            width: parent.width
                            leftPadding: 32
                            visible: text !== ""
                            font.bold: true
                            wrapMode: Text.Wrap
                            text: section.modelData.warning
                        }
                    }
                }
            }
        }
        TickBox {
            objectName: "resetsOthersBox"
            visible: transfer.mode === ProfileTransfer.Importing
            text: qsTr("In these groups, reset what the file doesn't mention")
            checked: transfer.resetsOthers
            onToggled: transfer.resetsOthers = checked
        }
        Label {
            Layout.fillWidth: true
            visible: transfer.mode === ProfileTransfer.Importing && transfer.noteCount > 0
            wrapMode: Text.Wrap
            text: qsTr("Entries that aren't understood and are left out: %1").arg(transfer.noteCount)
        }
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "finishButton"
            text: transfer.mode === ProfileTransfer.Exporting ? qsTr("Export…") : transfer.mode === ProfileTransfer.Resetting ? qsTr("Reset") : qsTr("Import")
            need: transfer.mode === ProfileTransfer.Exporting ? qsTr("Choose at least one group.") : qsTr("Choose something that would change.")
            enabled: transfer.canFinish
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
        }
        PushButton {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Offers the unsaved work that a crash left.
Dialog {
    id: dialog

    // From DocumentModel::findRecoverable().
    property var copies: []

    signal recoverChosen(string id)
    signal deleteChosen(string id)

    function ask(found: var) {
        copies = found;
        if (found.length > 0)
            open();
    }

    anchors.centerIn: Overlay.overlay
    width: 520
    modal: true
    focus: true
    title: qsTr("Recover unsaved work?")

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Mulciber stopped before this was saved. Recovering doesn't change your files until you save.")
        }
        ListView {
            objectName: "recoverList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 240)
            clip: true
            spacing: 6
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            model: dialog.copies
            delegate: RowLayout {
                id: row

                required property var modelData

                width: ListView.view.width
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    textFormat: Text.PlainText
                    text: row.modelData.name
                }
                Label {
                    opacity: 0.7
                    text: row.modelData.time
                }
                PushButton {
                    objectName: "recoverButton"
                    text: qsTr("Recover")
                    tip: qsTr("Opens what was not saved.")
                    onClicked: {
                        dialog.recoverChosen(row.modelData.id);
                        dialog.close();
                    }
                    Accessible.name: qsTr("Recover “%1”").arg(row.modelData.name)
                }
                PushButton {
                    objectName: "deleteCopyButton"
                    text: qsTr("Delete")
                    tip: qsTr("Deletes the copy for good.")
                    onClicked: {
                        const id = row.modelData.id;
                        dialog.deleteChosen(id);
                        dialog.copies = dialog.copies.filter(copy => copy.id !== id);
                        if (dialog.copies.length === 0)
                            dialog.close();
                    }
                    Accessible.name: qsTr("Delete the unsaved work on “%1”").arg(row.modelData.name)
                }
            }
        }
    }

    footer: DialogButtonBox {
        PushButton {
            text: qsTr("Ask Again Next Time")
            tip: qsTr("Keeps the copy until the app starts again.")
            onClicked: dialog.close()
        }
    }
}

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The list of what is in the document, and what is wrong with the selected objects.
Pane {
    id: panel

    required property DocumentModel document

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: primitivePanel.hasKeyboard

    // The user is done with the keyboard here.
    signal escaped

    // The user chose a fault to look at.
    signal faultChosen(int row)

    readonly property alias faults: faultModel

    padding: 0

    component Mark: Rectangle {
        implicitWidth: 16
        implicitHeight: 16
        radius: 8
        color: "#c62828"

        Label {
            anchors.centerIn: parent
            color: "white"
            font.bold: true
            font.pixelSize: 12
            text: "!"
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Label {
            Layout.margins: 8
            font.bold: true
            text: qsTr("Objects")
        }

        ListView {
            id: objectList

            objectName: "objectList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            focus: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Objects")
            // Otherwise the arrows would move the selected objects.
            Keys.onShortcutOverride: event => event.accepted = event.modifiers === Qt.NoModifier && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
            ScrollBar.vertical: ScrollBar {}

            model: ObjectListModel {
                id: objectModel

                document: panel.document
            }

            delegate: ItemDelegate {
                id: row

                required property int index
                required property string name
                required property int depth
                required property string detail
                required property bool isFaulty
                required property bool selectable
                required property bool selected

                width: ListView.view.width
                leftPadding: 8 + 16 * depth
                highlighted: selected
                enabled: selectable
                Accessible.name: detail === "" ? name : qsTr("%1. %2").arg(name).arg(detail)
                Accessible.selected: selected
                onClicked: {
                    ListView.view.currentIndex = index;
                    ListView.view.forceActiveFocus();
                    objectModel.activate(index, Controls.clickAction());
                }

                // Shows where the keyboard is, which can be a row that isn't selected.
                Rectangle {
                    objectName: "keyboardMark"
                    anchors.fill: parent
                    visible: row.ListView.isCurrentItem && row.ListView.view.activeFocus
                    color: "transparent"
                    border.width: 2
                    border.color: row.highlighted ? row.palette.highlightedText : row.palette.highlight
                }

                contentItem: RowLayout {
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: row.highlighted ? row.palette.highlightedText : row.palette.text
                            font.bold: !row.selectable
                            text: row.name
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: row.detail !== ""
                            wrapMode: Text.Wrap
                            color: row.highlighted ? row.palette.highlightedText : row.palette.text
                            opacity: 0.8
                            font.pixelSize: 11
                            text: row.detail
                        }
                    }
                    Mark {
                        visible: row.isFaulty
                    }
                }
            }
        }

        PrimitivePanel {
            id: primitivePanel

            objectName: "primitivePanel"
            Layout.fillWidth: true
            Layout.margins: 8
            visible: panel.document.primitiveShape >= 0
            document: panel.document
            onEscaped: panel.escaped()
        }

        Label {
            Layout.margins: 8
            visible: faultList.visible
            font.bold: true
            text: qsTr("Faults of the selection")
        }

        ListView {
            id: faultList

            objectName: "faultList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, panel.height * 0.4)
            visible: count > 0
            clip: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Faults of the selection")
            Keys.onShortcutOverride: event => event.accepted = event.modifiers === Qt.NoModifier && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
            ScrollBar.vertical: ScrollBar {}

            model: FaultListModel {
                id: faultModel

                document: panel.document
            }

            delegate: ItemDelegate {
                id: fault

                required property int index
                required property string description
                required property bool hasPlace

                width: ListView.view.width
                enabled: hasPlace
                Accessible.name: description
                highlighted: ListView.isCurrentItem && ListView.view.activeFocus
                onClicked: {
                    ListView.view.currentIndex = index;
                    panel.faultChosen(index);
                }

                contentItem: Label {
                    wrapMode: Text.Wrap
                    color: fault.highlighted ? fault.palette.highlightedText : fault.palette.text
                    text: fault.description
                }
            }
        }
    }
}

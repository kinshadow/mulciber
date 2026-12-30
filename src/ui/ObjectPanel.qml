pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The list of what is in the document, and what is wrong with the selected objects.
Pane {
    id: panel

    required property DocumentModel document
    // Without the list, only what is about the selection is left.
    property bool showsList: true
    readonly property bool isEmpty: !showsList && document.primitiveShape < 0 && !textPanel.hasText && !document.hasHoles && faultList.count === 0

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: primitivePanel.hasKeyboard || textPanel.hasKeyboard || objectList.renamedRow >= 0

    // The user is done with the keyboard here.
    signal escaped

    // The user chose a fault to look at.
    signal faultChosen(int row)

    // The user wants to repair what is selected, or only one hole.
    signal repairChosen
    signal holeChosen(int row)
    property bool canRepair: true

    // The user wants to cut the holes of what is selected.
    signal cutHolesChosen

    readonly property alias faults: faultModel

    // Lets the user type another name for the selected object, or for the row with the keyboard.
    function rename() {
        const row = objectList.activeFocus && objectList.currentIndex >= 0 ? objectList.currentIndex : objectModel.firstSelected();
        if (row >= 0) {
            objectList.currentIndex = row;
            objectList.positionViewAtIndex(row, ListView.Contain);
            objectList.renamedRow = row;
        }
    }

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
            visible: panel.showsList
            font.bold: true
            text: qsTr("Objects")
        }

        ListView {
            id: objectList

            // The row whose name is being typed, or -1.
            property int renamedRow: -1
            // Where the row that is being dragged would go, or -1.
            property int dropRow: -1

            onCountChanged: renamedRow = -1

            objectName: "objectList"
            visible: panel.showsList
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
                required property bool isPlate
                required property bool selected
                required property string ownName
                required property bool isObject
                required property bool isShown
                required property bool isLocked

                readonly property color textColor: highlighted ? palette.highlightedText : palette.text
                // A row that is going away has the number -1.
                readonly property bool isRenamed: index >= 0 && objectList.renamedRow === index
                // What the pictures show, in words.
                readonly property string state: [detail, isShown ? "" : qsTr("Hidden"), isLocked ? qsTr("Locked") : ""].filter(text => text !== "").join(" · ")

                objectName: "objectRow" + index
                width: ListView.view.width
                leftPadding: 8 + 16 * depth
                rightPadding: 4
                highlighted: selected
                Accessible.name: state === "" ? name : qsTr("%1. %2").arg(name).arg(state)
                Accessible.selected: selected
                onClicked: {
                    ListView.view.currentIndex = index;
                    ListView.view.forceActiveFocus();
                    objectModel.activate(index, Controls.clickAction());
                }
                onDoubleClicked: objectList.renamedRow = index

                DragHandler {
                    enabled: row.isObject && !row.isRenamed
                    target: null
                    // Fingers scroll.
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    // Before the list starts to scroll.
                    dragThreshold: 5
                    onCentroidChanged: {
                        if (active) {
                            const place = row.mapToItem(objectList.contentItem, centroid.position);
                            objectList.dropRow = objectList.indexAt(objectList.width / 2, place.y);
                        }
                    }
                    onActiveChanged: {
                        if (!active) {
                            const target = objectList.dropRow;
                            objectList.dropRow = -1;
                            objectModel.moveTo(row.index, target);
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 3
                    visible: objectList.dropRow === row.index
                    color: row.palette.highlight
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
                        opacity: row.isShown ? 1 : 0.5

                        Loader {
                            Layout.fillWidth: true
                            active: row.isRenamed
                            visible: active
                            sourceComponent: TextField {
                                objectName: "nameField"
                                text: row.ownName
                                Accessible.name: qsTr("Name")
                                Component.onCompleted: {
                                    forceActiveFocus();
                                    selectAll();
                                }
                                onEditingFinished: {
                                    if (row.isRenamed) {
                                        objectList.renamedRow = -1;
                                        objectList.forceActiveFocus();
                                        objectModel.rename(row.index, text);
                                    }
                                }
                                Keys.onEscapePressed: {
                                    objectList.renamedRow = -1;
                                    objectList.forceActiveFocus();
                                }
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: !row.isRenamed
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            color: row.textColor
                            font.bold: row.isPlate
                            text: row.name
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: row.detail !== ""
                            wrapMode: Text.Wrap
                            color: row.textColor
                            opacity: 0.8
                            font.pixelSize: 11
                            text: row.detail
                        }
                    }
                    Mark {
                        visible: row.isFaulty
                    }
                    RowButton {
                        objectName: "deletePlateButton"
                        tip: qsTr("Delete the plate and everything on it")
                        visible: row.isPlate && row.hovered
                        picture: RowButton.Bin
                        color: row.textColor
                        onClicked: objectModel.removePlate(row.index)
                    }
                    RowButton {
                        objectName: "lockButton"
                        tip: row.isLocked ? qsTr("Unlock") : qsTr("Lock, so that nothing changes it")
                        visible: row.isObject && (row.isLocked || row.hovered || row.selected)
                        picture: RowButton.Lock
                        isOn: row.isLocked
                        color: row.textColor
                        onClicked: objectModel.setLocked(row.index, !row.isLocked)
                    }
                    RowButton {
                        objectName: "eyeButton"
                        tip: row.isShown ? qsTr("Hide") : qsTr("Show")
                        visible: row.isObject
                        picture: RowButton.Eye
                        isOn: row.isShown
                        color: row.textColor
                        onClicked: {
                            if (!row.isShown && panel.document.isIsolated)
                                panel.document.isolateSelection();
                            else
                                objectModel.setShown(row.index, !row.isShown);
                        }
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

        TextPanel {
            id: textPanel

            objectName: "textPanel"
            Layout.fillWidth: true
            Layout.margins: 8
            visible: hasText
            document: panel.document
            onEscaped: panel.escaped()

            Connections {
                target: panel.document

                function onTextAdded() {
                    textPanel.edit();
                }
            }
        }

        RowLayout {
            objectName: "holeRow"
            Layout.margins: 8
            visible: panel.document.hasHoles

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Holes can be moved until they are cut.")
            }
            PushButton {
                objectName: "cutHolesButton"
                enabled: panel.canRepair
                text: panel.document.selectedPartRole === primitivePanel.holeRole ? qsTr("Cut This Hole") : qsTr("Cut Holes")
                tip: qsTr("Cuts them out of the object for good. Until then they can be moved.")
                need: qsTr("Finish the repair first.")
                onClicked: panel.cutHolesChosen()
            }
        }

        RowLayout {
            Layout.margins: 8
            visible: faultList.visible

            Label {
                Layout.fillWidth: true
                font.bold: true
                text: qsTr("Faults of the selection")
            }
            PushButton {
                objectName: "repairButton"
                enabled: panel.canRepair
                text: qsTr("Repair")
                tip: qsTr("Mends the faults that are listed here.")
                need: qsTr("Finish the repair first.")
                onClicked: panel.repairChosen()
            }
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
                required property bool isHole

                width: ListView.view.width
                enabled: hasPlace
                Accessible.name: description
                highlighted: ListView.isCurrentItem && ListView.view.activeFocus
                onClicked: {
                    ListView.view.currentIndex = index;
                    panel.faultChosen(index);
                }

                contentItem: RowLayout {
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: fault.highlighted ? fault.palette.highlightedText : fault.palette.text
                        text: fault.description
                    }
                    PushButton {
                        objectName: "fillButton"
                        visible: fault.isHole
                        enabled: panel.canRepair
                        text: qsTr("Fill")
                        tip: qsTr("Closes this opening.")
                        need: qsTr("Finish the repair first.")
                        Accessible.name: qsTr("Fill: %1").arg(fault.description)
                        onClicked: panel.holeChosen(fault.index)
                    }
                }
            }
        }

        // Takes the place of the list.
        Item {
            Layout.fillHeight: true
            visible: !panel.showsList
        }
    }
}

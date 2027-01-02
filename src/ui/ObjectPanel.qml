pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The list of what is in the document, and what is wrong with the selected objects.
Pane {
    id: panel

    required property DocumentModel document
    // While it edits a mesh, the shells of that take the place of the objects.
    required property MeshEditTool meshTool
    required property MeshFaultModel meshFaults
    readonly property bool showsShells: showsList && meshTool.isEditing
    // Without the list, only what is about the selection is left.
    property bool showsList: true
    // Something about the selection is shown.
    readonly property bool hasProperties: document.primitiveShape >= 0 || textPanel.hasText || document.hasOutline || document.hasHoles || faultList.count > 0
    readonly property bool isEmpty: !showsList && !hasProperties
    // How wide the list can be at most.
    property real room: 800

    readonly property int listWidth: listEdge.isDragged ? listEdge.draggedWidth : UserSettings.listWidth
    // Or else only pictures. A name that is being typed needs its place.
    readonly property bool showsNames: listWidth > 0 || objectList.renamedRow >= 0
    // Without a wide list there is no place for what is about the selection. It is on a card over the
    // view then, so that selecting something never changes the size of that.
    readonly property bool hasCard: hasProperties && !(showsList && showsNames)
    // Where the card is, for what must not be hidden below it. Empty without one.
    readonly property rect cardArea: hasCard ? Qt.rect(x + properties.x, y + properties.y, properties.width, properties.height) : Qt.rect(0, 0, 0, 0)
    // How far from the top the card is.
    property real cardTop: 12
    readonly property bool hasOnlyFaults: document.primitiveShape < 0 && !textPanel.hasText && !document.hasOutline && !document.hasHoles
    // Faults can wait, but sizes are there to be changed. Kept until the window closes.
    property bool foldsFaults: true
    property bool foldsOthers: false
    readonly property bool isFolded: hasCard && (hasOnlyFaults ? foldsFaults : foldsOthers)

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: primitivePanel.hasKeyboard || textPanel.hasKeyboard || objectList.renamedRow >= 0 || meshPanel.hasKeyboard

    // The user is done with the keyboard here.
    signal escaped

    // The user chose a fault to look at.
    signal faultChosen(int row)

    // The user wants to repair what is selected, or only one hole.
    signal repairChosen
    signal holeChosen(int row)
    property bool canRepair: true

    // The user wants to see the selected shell, or to extract what is selected.
    signal shellZoomed
    signal extractChosen
    signal meshActionChosen(string action)

    // The user wants to cut the holes of what is selected.
    signal cutHolesChosen
    signal editOutlineChosen

    readonly property alias faults: faultModel

    // What the card says in its first line.
    readonly property string cardTitle: {
        const faults = faultList.count === 1 ? qsTr("1 fault") : faultList.count > 1 ? qsTr("%1 faults").arg(faultList.count) : "";
        if (hasOnlyFaults)
            return faults;
        if (!isFolded)
            return qsTr("Properties");
        return [document.primitiveShape >= 0 ? qsTr("Shape") : "", textPanel.hasText ? qsTr("Text") : "", document.hasOutline ? qsTr("Outline") : "", document.hasHoles ? qsTr("Holes") : "", faults].filter(text => text !== "").join(" · ");
    }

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
    width: {
        if (!showsList)
            return 0;
        if (!showsNames)
            return 68;
        return Math.min(room, listWidth > 0 ? listWidth : UserSettings.usualListWidth());
    }

    ColumnLayout {
        id: listColumn

        width: parent.width
        height: panel.hasCard ? parent.height : properties.y
        visible: panel.showsList && !panel.showsShells
        spacing: 0

        Label {
            Layout.margins: 8
            visible: panel.showsNames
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
                required property bool needsRepair
                required property bool isOutside
                required property int plateNumber
                required property var picture

                readonly property bool isPart: !isPlate && !isObject
                readonly property color textColor: highlighted ? palette.highlightedText : palette.text
                // A row that is going away has the number -1.
                readonly property bool isRenamed: index >= 0 && objectList.renamedRow === index
                // What the pictures show, in words.
                readonly property string state: [detail, isShown ? "" : qsTr("Hidden"), isLocked ? qsTr("Locked") : ""].filter(text => text !== "").join(" · ")

                objectName: "objectRow" + index
                width: ListView.view.width
                leftPadding: panel.showsNames ? 8 + 16 * depth : 8
                rightPadding: 4
                topPadding: 3
                bottomPadding: 3
                highlighted: selected
                Accessible.name: state === "" ? name : qsTr("%1. %2").arg(name).arg(state)
                Accessible.selected: selected
                onClicked: {
                    ListView.view.currentIndex = index;
                    ListView.view.forceActiveFocus();
                    objectModel.activate(index, Controls.clickAction());
                }
                onDoubleClicked: objectList.renamedRow = index

                HelpTip {
                    // Without names, this is all that says which object it is.
                    name: panel.showsNames ? "" : [row.name, row.state].filter(line => line !== "").join("\n")
                    text: panel.showsNames ? row.state : ""
                    // The buttons have their own.
                    isQuiet: binButton.hovered || lockButton.hovered || eyeButton.hovered || objectList.dropRow >= 0 || row.isRenamed
                }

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

                    Item {
                        id: pictures

                        readonly property int size: panel.showsNames ? (row.isObject ? 32 : 24) : row.isPart ? 32 : 44

                        objectName: "pictures"
                        visible: !row.isPlate || !panel.showsNames
                        Layout.alignment: Qt.AlignCenter
                        implicitWidth: size
                        implicitHeight: row.isPlate ? 24 : size

                        PictureItem {
                            objectName: "picture"
                            anchors.fill: parent
                            visible: !row.isPlate
                            opacity: row.isShown ? 1 : 0.35
                            image: row.picture
                        }
                        Rectangle {
                            anchors.fill: parent
                            visible: row.isPlate
                            radius: 3
                            color: "transparent"
                            border.width: 1
                            border.color: row.textColor

                            Label {
                                anchors.centerIn: parent
                                font.bold: true
                                color: row.textColor
                                text: row.plateNumber
                            }
                        }
                        // Each has its own corner, so that all of them can be there. With names, the
                        // buttons show the upper two.
                        StateMark {
                            objectName: "hiddenMark"
                            anchors.left: parent.left
                            anchors.top: parent.top
                            visible: !panel.showsNames && row.isObject && !row.isShown
                            picture: RowPicture.Eye
                            isOn: false
                        }
                        StateMark {
                            objectName: "lockedMark"
                            anchors.right: parent.right
                            anchors.top: parent.top
                            visible: !panel.showsNames && row.isObject && row.isLocked
                            picture: RowPicture.Lock
                        }
                        StateMark {
                            objectName: "outsideMark"
                            anchors.left: parent.left
                            anchors.bottom: parent.bottom
                            visible: row.isOutside
                            picture: RowPicture.Outside
                        }
                        StateMark {
                            objectName: "repairMark"
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            visible: row.needsRepair
                            picture: RowPicture.Exclamation
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: panel.showsNames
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
                    RowButton {
                        id: binButton

                        objectName: "deletePlateButton"
                        tip: qsTr("Delete the plate and everything on it")
                        visible: panel.showsNames && row.isPlate && row.hovered
                        picture: RowPicture.Bin
                        color: row.textColor
                        onClicked: objectModel.removePlate(row.index)
                    }
                    RowButton {
                        id: lockButton

                        objectName: "lockButton"
                        tip: row.isLocked ? qsTr("Unlock") : qsTr("Lock, so that nothing changes it")
                        visible: panel.showsNames && row.isObject && (row.isLocked || row.hovered || row.selected)
                        picture: RowPicture.Lock
                        isOn: row.isLocked
                        color: row.textColor
                        onClicked: objectModel.setLocked(row.index, !row.isLocked)
                    }
                    RowButton {
                        id: eyeButton

                        objectName: "eyeButton"
                        tip: row.isShown ? qsTr("Hide") : qsTr("Show")
                        visible: panel.showsNames && row.isObject
                        picture: RowPicture.Eye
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
    }

    MeshPanel {
        id: meshPanel

        objectName: "meshPanel"
        anchors.fill: parent
        visible: panel.showsShells
        tool: panel.meshTool
        faults: panel.meshFaults
        document: panel.document
        isWide: panel.showsNames
        onEscaped: panel.escaped()
        onShellZoomed: panel.shellZoomed()
        onExtractChosen: panel.extractChosen()
        onActionChosen: action => panel.meshActionChosen(action)
    }

    Pane {
        id: properties

        objectName: "propertiesPane"
        x: panel.hasCard ? -width - 12 : 0
        // A tall one starts higher, so that its end stays in the window.
        y: panel.hasCard ? Math.max(12, Math.min(panel.cardTop, parent.height - height - 12)) : parent.height - height
        width: !panel.hasCard ? parent.width : panel.isFolded ? implicitWidth : 260
        height: visible ? implicitHeight : 0
        visible: panel.hasProperties
        padding: panel.hasCard ? 1 : 0
        bottomPadding: panel.hasCard && !panel.isFolded ? 6 : padding

        background: Rectangle {
            visible: panel.hasCard
            color: properties.palette.window
            border.color: properties.palette.mid
            radius: 4
        }

        contentItem: ColumnLayout {
            spacing: 0

            RowLayout {
                visible: panel.hasCard
                Layout.margins: 4
                spacing: 6

                PushButton {
                    objectName: "foldButton"
                    flat: true
                    focusPolicy: Qt.TabFocus
                    text: (panel.isFolded ? "▸ " : "▾ ") + panel.cardTitle
                    tip: panel.isFolded ? qsTr("Shows what is about the selection.") : qsTr("Leaves only this line.")
                    Accessible.name: panel.cardTitle
                    onClicked: {
                        if (panel.hasOnlyFaults)
                            panel.foldsFaults = !panel.foldsFaults;
                        else
                            panel.foldsOthers = !panel.foldsOthers;
                    }
                }
                Item {
                    Layout.fillWidth: true
                    visible: !panel.isFolded
                }
                StateMark {
                    visible: faultList.count > 0
                    picture: RowPicture.Exclamation
                }
                PushButton {
                    objectName: "cardRepairButton"
                    visible: faultList.count > 0 && (panel.isFolded || panel.hasOnlyFaults)
                    enabled: panel.canRepair
                    text: qsTr("Repair")
                    tip: qsTr("Mends the faults of the selection.")
                    need: qsTr("Finish the repair first.")
                    onClicked: panel.repairChosen()
                }
            }

            PrimitivePanel {
                id: primitivePanel

                objectName: "primitivePanel"
                Layout.fillWidth: true
                Layout.margins: 8
                visible: panel.document.primitiveShape >= 0 && !panel.isFolded
                document: panel.document
                onEscaped: panel.escaped()
            }

            TextPanel {
                id: textPanel

                objectName: "textPanel"
                Layout.fillWidth: true
                Layout.margins: 8
                visible: hasText && !panel.isFolded
                document: panel.document
                onEscaped: panel.escaped()

                Connections {
                    target: panel.document

                    function onTextAdded() {
                        panel.foldsOthers = false;
                        textPanel.edit();
                    }
                }
            }

            PushButton {
                objectName: "editOutlineButton"
                Layout.margins: 8
                visible: panel.document.hasOutline && !panel.isFolded
                enabled: panel.canRepair
                text: qsTr("Edit Outline…")
                tip: qsTr("Opens the drawing that this was made of, to change its shape or its depth.")
                need: qsTr("Finish the repair first.")
                onClicked: panel.editOutlineChosen()
            }

            RowLayout {
                objectName: "holeRow"
                Layout.margins: 8
                visible: panel.document.hasHoles && !panel.isFolded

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
                visible: faultList.visible && !(panel.hasCard && panel.hasOnlyFaults)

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
                visible: count > 0 && !panel.isFolded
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
        }
    }

    ListEdge {
        id: listEdge

        objectName: "listEdge"
        x: listColumn.x - width / 2
        height: parent.height
        visible: panel.showsList
        listWidth: panel.listWidth
        space: panel.contentItem
    }
}

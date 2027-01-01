pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The shells of the mesh that is being edited, and its faults. Takes the place of the object list.
Item {
    id: panel

    required property MeshEditTool tool
    required property MeshFaultModel faults
    required property DocumentModel document
    // Or else there is only place for numbers.
    property bool isWide: true
    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: limits.activeFocus

    // The user is done with the keyboard here.
    signal escaped
    // The user wants to see the selected shell, or to extract what is selected.
    signal shellZoomed
    signal extractChosen
    // The user wants to do this, such as a repair.
    signal actionChosen(string action)

    MeshShellModel {
        id: shells

        tool: panel.tool
        // A click in the view may select one that is far down.
        onFirstSelectedChanged: {
            if (firstSelected >= 0 && !list.activeFocus)
                list.positionViewAtIndex(firstSelected, ListView.Contain);
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Label {
            objectName: "shellTitle"
            Layout.fillWidth: true
            Layout.margins: 8
            elide: Text.ElideRight
            font.bold: true
            text: !panel.isWide ? qsTr("Shells") : shells.isKnown ? qsTr("Shells: %1").arg(shells.count.toLocaleString(Qt.locale(), "f", 0)) : qsTr("Looking for shells…")
        }

        ListView {
            id: list

            property int hoveredRow: -1

            onHoveredRowChanged: shells.hover(hoveredRow)

            objectName: "shellList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Shells")
            Keys.onShortcutOverride: event => event.accepted = event.modifiers === Qt.NoModifier && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
            ScrollBar.vertical: ScrollBar {}

            model: shells

            delegate: ItemDelegate {
                id: row

                required property int index
                required property string name
                required property string size
                required property string detail
                required property string triangles
                required property bool isFaulty
                required property bool isSelected

                readonly property color textColor: highlighted ? palette.highlightedText : palette.text

                objectName: "shellRow" + index
                width: ListView.view.width
                leftPadding: 8
                rightPadding: 8
                topPadding: 3
                bottomPadding: 3
                highlighted: isSelected
                Accessible.name: [name, size, detail].filter(text => text !== "").join(". ")
                Accessible.selected: isSelected
                onHoveredChanged: {
                    // The next row may say so before the last one does.
                    if (hovered)
                        ListView.view.hoveredRow = index;
                    else if (ListView.view.hoveredRow === index)
                        ListView.view.hoveredRow = -1;
                }
                onClicked: {
                    ListView.view.currentIndex = index;
                    ListView.view.forceActiveFocus();
                    shells.activate(index, Controls.clickAction());
                }
                onDoubleClicked: {
                    shells.activate(index, "");
                    panel.shellZoomed();
                }

                HelpTip {
                    name: panel.isWide ? "" : [row.name, row.size].join("\n")
                    text: [row.triangles, row.detail].filter(line => line !== "").join("\n")
                }

                // Shows where the keyboard is, which can be a row that isn't selected.
                Rectangle {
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
                            color: row.textColor
                            text: panel.isWide ? row.name : row.index + 1
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: panel.isWide
                            wrapMode: Text.Wrap
                            color: row.textColor
                            opacity: 0.8
                            font.pixelSize: 11
                            text: row.detail === "" ? row.size : row.size + "\n" + row.detail
                        }
                    }
                    StateMark {
                        visible: row.isFaulty
                        picture: RowPicture.Exclamation
                    }
                }
            }
        }

        ComboBox {
            id: shellKind

            objectName: "shellKind"
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.topMargin: 8
            visible: panel.isWide
            focusPolicy: Qt.TabFocus
            readonly property int shellKinds: 4
            readonly property bool isForShells: currentIndex < shellKinds

            // In the order of MeshEditTool.ShellKind, and then of MeshEditTool.TriangleKind.
            model: [qsTr("Shells smaller than"), qsTr("Shells hidden inside others"), qsTr("Cavities"), qsTr("Shells that are inside out"), qsTr("Triangles with sides below"), qsTr("Triangles with a side above")]
            Accessible.name: qsTr("What to select")
        }
        RowLayout {
            Layout.margins: 8
            visible: panel.isWide

            FocusScope {
                id: limits

                visible: shellKind.currentIndex === MeshEditTool.Small || !shellKind.isForShells
                implicitWidth: limitField.implicitWidth
                implicitHeight: limitField.implicitHeight

                NumberField {
                    id: limitField

                    objectName: "shellLimit"
                    // In the unit that the user sees.
                    property real limit: 1

                    implicitWidth: 56
                    name: shellKind.isForShells ? qsTr("Largest size of small shells") : qsTr("Length of the sides")
                    value: limit
                    onEntered: number => limit = number
                    onEscaped: panel.escaped()
                }
            }
            Label {
                visible: limits.visible
                text: UserSettings.unitName
            }
            PushButton {
                objectName: "selectShellsButton"
                Layout.fillWidth: true
                focusPolicy: Qt.TabFocus
                enabled: shells.isKnown && !panel.tool.isWorking
                text: qsTr("Select")
                tip: shellKind.isForShells ? qsTr("Selects all such shells, so that you can look at them first, and then delete them. Small ones have a width, depth and height below the number.") : qsTr("Selects all such triangles, for example to simplify the small ones or to divide the large ones.")
                need: qsTr("Wait until the shells are known.")
                onClicked: {
                    const limit = limitField.limit * UserSettings.unitMillimeters;
                    if (shellKind.isForShells)
                        panel.tool.selectShells(shellKind.currentIndex, limit);
                    else
                        panel.tool.selectTriangles(shellKind.currentIndex - shellKind.shellKinds, limit);
                }
            }
        }
        PushButton {
            objectName: "extractShellsButton"
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.bottomMargin: 8
            visible: panel.isWide && panel.tool.kind === MeshEditTool.Shells && panel.tool.count > 0
            focusPolicy: Qt.TabFocus
            enabled: !panel.tool.isWorking
            text: qsTr("Extract %1…").arg(panel.tool.summary)
            tip: qsTr("Makes an object or a part of what is selected, in the same place.")
            need: qsTr("Wait until the last change is done.")
            onClicked: panel.extractChosen()
        }

        RowLayout {
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            visible: panel.isWide

            Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                font.bold: true
                text: qsTr("Saved Selections")
            }
            ActionButton {
                objectName: "saveSelection"
                actionId: "mesh.save_selection"
                focusPolicy: Qt.TabFocus
                enabled: panel.tool.count > 0 && !panel.tool.isWorking
                text: qsTr("Save…")
                tip: qsTr("Gives a name to what is selected, so that you can select it again with a click. Kept until you leave the mesh.")
                need: qsTr("Select something first.")
                onClicked: panel.actionChosen(actionId)
            }
        }
        ListView {
            id: savedList

            objectName: "savedList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 120)
            visible: panel.isWide && count > 0
            clip: true
            activeFocusOnTab: true
            boundsBehavior: Flickable.StopAtBounds
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Saved selections")
            Keys.onShortcutOverride: event => event.accepted = event.modifiers === Qt.NoModifier && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
            ScrollBar.vertical: ScrollBar {}
            model: panel.tool.saved

            delegate: ItemDelegate {
                id: savedRow

                required property int index
                required property var modelData

                objectName: "savedRow" + index
                width: ListView.view.width
                leftPadding: 8
                rightPadding: 8
                topPadding: 3
                bottomPadding: 3
                Accessible.name: [modelData.name, modelData.summary].join(". ")
                onClicked: {
                    ListView.view.currentIndex = index;
                    panel.tool.selectSaved(index, Controls.clickAction());
                }

                HelpTip {
                    text: savedRow.modelData.isEmpty ? qsTr("Undo may bring it back.") : qsTr("Selects this again.")
                }

                Rectangle {
                    anchors.fill: parent
                    visible: savedRow.ListView.isCurrentItem && savedRow.ListView.view.activeFocus
                    color: "transparent"
                    border.width: 2
                    border.color: savedRow.palette.highlight
                }

                contentItem: RowLayout {
                    spacing: 8
                    opacity: savedRow.modelData.isEmpty ? 0.6 : 1

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: savedRow.modelData.name
                        }
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            opacity: 0.8
                            font.pixelSize: 11
                            text: savedRow.modelData.summary
                        }
                    }
                    RowButton {
                        objectName: "removeSaved" + savedRow.index
                        tip: qsTr("Forget this name")
                        picture: RowPicture.Bin
                        color: savedRow.palette.text
                        onClicked: panel.tool.removeSaved(savedRow.index)
                    }
                }
            }
        }

        Label {
            Layout.margins: 8
            Layout.bottomMargin: 2
            visible: panel.isWide
            font.bold: true
            text: qsTr("Faults")
        }
        Label {
            objectName: "noMeshFaults"
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.bottomMargin: 8
            visible: panel.isWide && panel.faults.count === 0
            wrapMode: Text.Wrap
            text: panel.faults.isChecked ? qsTr("None. The mesh is closed.") : qsTr("Checking…")
        }
        ListView {
            id: faultList

            objectName: "meshFaultList"
            Layout.fillWidth: true
            Layout.preferredHeight: contentHeight
            visible: panel.isWide && panel.faults.count > 0
            interactive: false
            activeFocusOnTab: true
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Faults")
            Keys.onShortcutOverride: event => event.accepted = event.modifiers === Qt.NoModifier && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
            model: panel.faults

            delegate: ItemDelegate {
                id: fault

                required property int index
                required property string description
                required property bool isCurrent

                objectName: "meshFault" + index
                width: ListView.view.width
                leftPadding: 8
                rightPadding: 8
                topPadding: 3
                bottomPadding: 3
                highlighted: isCurrent
                text: description
                Accessible.name: description
                Accessible.selected: isCurrent
                onClicked: {
                    ListView.view.currentIndex = index;
                    ListView.view.forceActiveFocus();
                    panel.faults.choose(index);
                }

                HelpTip {
                    text: qsTr("Selects the next one of these and moves the camera to it.")
                }

                Rectangle {
                    anchors.fill: parent
                    visible: fault.ListView.isCurrentItem && fault.ListView.view.activeFocus
                    color: "transparent"
                    border.width: 2
                    border.color: fault.highlighted ? fault.palette.highlightedText : fault.palette.highlight
                }

                contentItem: Label {
                    wrapMode: Text.Wrap
                    color: fault.highlighted ? fault.palette.highlightedText : fault.palette.text
                    text: fault.description
                }
            }
        }
        RowLayout {
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.topMargin: 4
            Layout.bottomMargin: 8
            visible: panel.isWide && panel.faults.count > 0

            ActionButton {
                objectName: "previousFault"
                actionId: "mesh.previous_fault"
                text: qsTr("Previous")
                tip: qsTr("Selects the fault before this one and moves the camera to it.")
                onClicked: panel.actionChosen(actionId)
            }
            Label {
                objectName: "faultPosition"
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: panel.faults.currentText
            }
            ActionButton {
                objectName: "nextFault"
                actionId: "mesh.next_fault"
                text: qsTr("Next")
                tip: qsTr("Selects the next fault and moves the camera to it.")
                onClicked: panel.actionChosen(actionId)
            }
        }
        PushButton {
            objectName: "allFaults"
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.bottomMargin: 8
            visible: panel.isWide && panel.faults.canChooseAll
            focusPolicy: Qt.TabFocus
            actionId: "mesh.all_faults"
            enabled: !panel.tool.isWorking
            text: qsTr("Select All of This Kind")
            tip: qsTr("Selects every place with this kind of fault, and shows them all.")
            need: qsTr("Wait until the last change is done.")
            onClicked: panel.actionChosen(actionId)
        }
        RowLayout {
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.bottomMargin: 8
            visible: panel.isWide && panel.faults.repairs.length > 0

            Repeater {
                model: panel.faults.repairs

                PushButton {
                    required property string modelData

                    objectName: "repair:" + modelData
                    Layout.fillWidth: true
                    focusPolicy: Qt.TabFocus
                    actionId: modelData
                    enabled: !panel.tool.isWorking
                    text: ({
                            "mesh.fill_holes": qsTr("Fill…"),
                            "mesh.stitch": qsTr("Stitch…"),
                            "mesh.thicken": qsTr("Thicken…"),
                            "mesh.turn_faces": qsTr("Turn Over…"),
                            "mesh.remove_faulty": qsTr("Remove…"),
                            "mesh.split_shared": qsTr("Separate…"),
                            "mesh.resolve_crossings": qsTr("Resolve…"),
                            "mesh.wrap": qsTr("Rebuild…")
                        })[modelData]
                    tip: ({
                            "mesh.fill_holes": qsTr("Closes the selected holes, or all if nothing is selected."),
                            "mesh.thicken": qsTr("Makes a solid of a surface that isn't meant to be closed, with a second side behind it."),
                            "mesh.stitch": qsTr("Joins open edges that are near to each other."),
                            "mesh.turn_faces": qsTr("Turns the selected faces over. If nothing is selected, turns those that face the wrong way."),
                            "mesh.remove_faulty": qsTr("Removes double faces and those without area, in the whole part."),
                            "mesh.split_shared": qsTr("Separates edges that more than two faces share, in the whole part."),
                            "mesh.resolve_crossings": qsTr("Cuts closed shells where they cross, and keeps only the outside."),
                            "mesh.wrap": qsTr("Builds a new surface for what is selected, or around the whole part if nothing is, for what can't be repaired otherwise. Details smaller than the precision are lost.")
                        })[modelData]
                    need: qsTr("Wait until the last change is done.")
                    onClicked: panel.actionChosen(modelData)
                }
            }
        }
    }
}

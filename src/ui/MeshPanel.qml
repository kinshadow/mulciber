pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The shells of the mesh that is being edited, and its faults. Takes the place of the object list.
Item {
    id: panel

    required property MeshEditTool tool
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

        RowLayout {
            Layout.margins: 8
            visible: panel.isWide && shells.count > 1

            Label {
                text: qsTr("Smaller than")
            }
            FocusScope {
                id: limits

                implicitWidth: limitField.implicitWidth
                implicitHeight: limitField.implicitHeight

                NumberField {
                    id: limitField

                    objectName: "shellLimit"
                    // In the unit that the user sees.
                    property real limit: 1

                    implicitWidth: 56
                    name: qsTr("Largest size of small shells")
                    value: limit
                    onEntered: number => limit = number
                    onEscaped: panel.escaped()
                }
            }
            Label {
                Layout.fillWidth: true
                text: UserSettings.unitName
            }
            PushButton {
                objectName: "selectSmallButton"
                focusPolicy: Qt.TabFocus
                enabled: shells.isKnown && !panel.tool.isWorking
                text: qsTr("Select")
                tip: qsTr("Selects all shells whose width, depth and height are smaller than this.")
                need: qsTr("Wait until the shells are known.")
                onClicked: panel.tool.selectSmallShells(limitField.limit * UserSettings.unitMillimeters)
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

        Label {
            Layout.margins: 8
            Layout.bottomMargin: 2
            visible: panel.isWide
            font.bold: true
            text: qsTr("Faults")
        }
        Label {
            objectName: "meshFaults"
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.bottomMargin: 8
            visible: panel.isWide
            wrapMode: Text.Wrap
            text: !shells.isChecked ? qsTr("Checking…") : shells.faults.length === 0 ? qsTr("None. The mesh is closed.") : shells.faults.join("\n")
        }
    }
}

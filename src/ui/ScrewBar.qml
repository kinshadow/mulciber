import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The kind, size and place of a hole for a screw.
Pane {
    id: bar

    required property ScrewTool tool

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    component LengthField: PlaneField {
        property double length: 0

        signal lengthEntered(double length)

        value: length / UserSettings.unitMillimeters
        decimals: UserSettings.unitDecimals
        unit: UserSettings.unitName
        onEntered: number => lengthEntered(number * UserSettings.unitMillimeters)
    }

    ColumnLayout {
        spacing: 8

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Screw hole")
                font.bold: true
            }
            ComboBox {
                objectName: "screwKindBox"
                focusPolicy: Qt.TabFocus
                implicitWidth: 170
                // In the order of ScrewHoleKind in core/geometry/screw_hole.h.
                model: [qsTr("Plain"), qsTr("Flat head"), qsTr("Socket head"), qsTr("Heat-set insert"), qsTr("Hex nut")]
                currentIndex: bar.tool.kind
                onActivated: index => bar.tool.kind = index
                Accessible.name: qsTr("What the hole is for")
            }
            ComboBox {
                objectName: "screwSizeBox"
                focusPolicy: Qt.TabFocus
                implicitWidth: 90
                model: bar.tool.sizes
                currentIndex: bar.tool.sizes.indexOf(bar.tool.size)
                onActivated: index => bar.tool.size = bar.tool.sizes[index]
                Accessible.name: qsTr("Size of the screw")
            }
            ComboBox {
                objectName: "screwEndBox"
                focusPolicy: Qt.TabFocus
                implicitWidth: 190
                // In the order of ScrewTool::End in screw_tool.h.
                model: [qsTr("Through this wall"), qsTr("Through the object"), qsTr("To a depth")]
                currentIndex: bar.tool.end
                onActivated: index => bar.tool.end = index
                Accessible.name: qsTr("Where the hole ends")
            }
        }

        FocusScope {
            id: numbers

            implicitWidth: numberGrid.implicitWidth
            implicitHeight: numberGrid.implicitHeight

            GridLayout {
                id: numberGrid

                columns: 4
                columnSpacing: 12
                rowSpacing: 4

                LengthField {
                    text: qsTr("Hole")
                    fieldName: "screwWidth"
                    length: bar.tool.holeWidth
                    onLengthEntered: length => bar.tool.holeWidth = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.hasHead
                    text: bar.tool.kind === 4 ? qsTr("Nut") : qsTr("Head")
                    fieldName: "screwHeadWidth"
                    length: bar.tool.headWidth
                    onLengthEntered: length => bar.tool.headWidth = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    // The cone of a flat head says how deep it goes.
                    visible: bar.tool.hasHead && bar.tool.kind !== 1
                    text: bar.tool.kind === 4 ? qsTr("Nut depth") : qsTr("Head depth")
                    fieldName: "screwHeadDepth"
                    length: bar.tool.headDepth
                    onLengthEntered: length => bar.tool.headDepth = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.end === 2
                    text: qsTr("Depth")
                    fieldName: "screwDepth"
                    length: bar.tool.depth
                    onLengthEntered: length => bar.tool.depth = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    text: qsTr("Allowance")
                    fieldName: "screwAllowance"
                    length: bar.tool.allowance
                    onLengthEntered: length => bar.tool.allowance = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.hasPlace
                    text: qsTr("Shift across")
                    fieldName: "screwShiftX"
                    length: bar.tool.shiftX
                    onLengthEntered: length => bar.tool.shiftX = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.hasPlace
                    text: qsTr("Shift up")
                    fieldName: "screwShiftY"
                    length: bar.tool.shiftY
                    onLengthEntered: length => bar.tool.shiftY = length
                    onEscaped: bar.escaped()
                }
            }
        }

        RowLayout {
            spacing: 8

            Label {
                id: message

                objectName: "screwHint"
                Layout.fillWidth: true
                Layout.preferredWidth: 260
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: bar.tool.problem !== "" ? bar.tool.problem : bar.tool.hasPlace ? bar.tool.summary : qsTr("Click where the hole should be.") + " " + bar.tool.summary
            }
            TickBox {
                objectName: "screwMiddleBox"
                focusPolicy: Qt.TabFocus
                text: qsTr("Middle of the face")
                tip: qsTr("Puts the hole in the middle of the face that you click.")
                checked: bar.tool.isInMiddle
                onToggled: {
                    bar.tool.isInMiddle = checked;
                    checked = Qt.binding(() => bar.tool.isInMiddle);
                }
            }
            PushButton {
                objectName: "screwBack"
                focusPolicy: Qt.TabFocus
                text: bar.tool.hasPlace ? qsTr("Back") : qsTr("Close")
                tip: bar.tool.hasPlace ? qsTr("Goes back to choosing a place.") : ""
                onClicked: bar.tool.back()
            }
            PushButton {
                objectName: "screwApply"
                focusPolicy: Qt.TabFocus
                text: qsTr("Add")
                tip: qsTr("Adds the hole to the object.")
                need: message.text
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

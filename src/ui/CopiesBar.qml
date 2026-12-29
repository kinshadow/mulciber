import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How many copies, and where.
Pane {
    id: bar

    required property CopyTool tool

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

    component CountField: PlaneField {
        property int count: 1

        signal countEntered(int count)

        value: count
        decimals: 0
        onEntered: number => countEntered(Math.round(Math.max(-1e6, Math.min(1e6, number))))
    }

    ColumnLayout {
        spacing: 8

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Copies")
                font.bold: true
            }
            ComboBox {
                objectName: "copiesPatternBox"
                focusPolicy: Qt.TabFocus
                implicitWidth: 150
                // In the order of CopyTool::Pattern in copy_tool.h.
                model: [qsTr("In rows"), qsTr("In a circle"), qsTr("Mirrored")]
                currentIndex: bar.tool.pattern
                onActivated: index => bar.tool.pattern = index
                Accessible.name: qsTr("How the copies are arranged")
            }
            ComboBox {
                objectName: "copiesAxisBox"
                visible: bar.tool.pattern === 1 && !bar.tool.hasPlace
                focusPolicy: Qt.TabFocus
                implicitWidth: 150
                model: [qsTr("Around X"), qsTr("Around Y"), qsTr("Around Z")]
                currentIndex: bar.tool.axis
                onActivated: index => bar.tool.axis = index
                Accessible.name: qsTr("Axis of the circle")
            }
            ComboBox {
                objectName: "copiesSideBox"
                visible: bar.tool.pattern === 2 && !bar.tool.hasPlace && !bar.tool.isPart
                focusPolicy: Qt.TabFocus
                implicitWidth: 150
                // In the order of CopyTool::Side in copy_tool.h.
                model: [qsTr("On the right"), qsTr("On the left"), qsTr("Behind it"), qsTr("In front of it"), qsTr("Above it"), qsTr("Below it")]
                currentIndex: bar.tool.side
                onActivated: index => bar.tool.side = index
                Accessible.name: qsTr("Where the mirrored copy goes")
            }
            ComboBox {
                objectName: "copiesPartSideBox"
                // A part goes to the other side of its object.
                visible: bar.tool.pattern === 2 && !bar.tool.hasPlace && bar.tool.isPart
                focusPolicy: Qt.TabFocus
                implicitWidth: 150
                model: [qsTr("Left to right"), qsTr("Front to back"), qsTr("Top to bottom")]
                currentIndex: Math.floor(bar.tool.side / 2)
                onActivated: index => bar.tool.side = index * 2
                Accessible.name: qsTr("How the part is mirrored in its object")
            }
        }

        FocusScope {
            id: numbers

            implicitWidth: numberGrid.implicitWidth
            implicitHeight: numberGrid.implicitHeight
            visible: bar.tool.pattern !== 2 || (!bar.tool.hasPlace && !bar.tool.isPart)

            GridLayout {
                id: numberGrid

                columns: 3
                columnSpacing: 12
                rowSpacing: 4

                CountField {
                    visible: bar.tool.pattern === 0
                    text: qsTr("Along X")
                    fieldName: "copiesCountX"
                    count: bar.tool.countX
                    onCountEntered: count => bar.tool.countX = count
                    onEscaped: bar.escaped()
                }
                CountField {
                    visible: bar.tool.pattern === 0
                    text: qsTr("Along Y")
                    fieldName: "copiesCountY"
                    count: bar.tool.countY
                    onCountEntered: count => bar.tool.countY = count
                    onEscaped: bar.escaped()
                }
                CountField {
                    visible: bar.tool.pattern === 0
                    text: qsTr("Along Z")
                    fieldName: "copiesCountZ"
                    count: bar.tool.countZ
                    onCountEntered: count => bar.tool.countZ = count
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.pattern === 0
                    text: qsTr("Gap X")
                    fieldName: "copiesGapX"
                    length: bar.tool.gapX
                    onLengthEntered: length => bar.tool.gapX = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.pattern === 0
                    text: qsTr("Gap Y")
                    fieldName: "copiesGapY"
                    length: bar.tool.gapY
                    onLengthEntered: length => bar.tool.gapY = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.pattern === 0
                    text: qsTr("Gap Z")
                    fieldName: "copiesGapZ"
                    length: bar.tool.gapZ
                    onLengthEntered: length => bar.tool.gapZ = length
                    onEscaped: bar.escaped()
                }
                CountField {
                    visible: bar.tool.pattern === 1
                    text: qsTr("Number")
                    fieldName: "copiesCount"
                    count: bar.tool.count
                    onCountEntered: count => bar.tool.count = count
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.pattern === 1 && !bar.tool.hasPlace
                    text: qsTr("Radius")
                    fieldName: "copiesRadius"
                    length: bar.tool.radius
                    onLengthEntered: length => bar.tool.radius = length
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    visible: bar.tool.pattern === 1
                    text: qsTr("Angle")
                    fieldName: "copiesSweep"
                    value: bar.tool.sweep
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.sweep = number
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.pattern === 2
                    text: qsTr("Gap")
                    fieldName: "copiesMirrorGap"
                    length: bar.tool.mirrorGap
                    onLengthEntered: length => bar.tool.mirrorGap = length
                    onEscaped: bar.escaped()
                }
            }
        }

        RowLayout {
            spacing: 8

            TickBox {
                objectName: "copiesTurnBox"
                visible: bar.tool.pattern === 1
                focusPolicy: Qt.TabFocus
                text: qsTr("Turn along")
                tip: qsTr("Each copy is turned as it goes around the center.")
                checked: bar.tool.turnsAlong
                onToggled: {
                    bar.tool.turnsAlong = checked;
                    checked = Qt.binding(() => bar.tool.turnsAlong);
                }
            }
            Label {
                id: message

                objectName: "copiesHint"
                Layout.fillWidth: true
                Layout.preferredWidth: 260
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    switch (bar.tool.pattern) {
                    case 0:
                        return qsTr("The numbers count the original too.");
                    case 1:
                        return bar.tool.hasPlace ? qsTr("The copies go around what you clicked.") : qsTr("Click a round hole, a pin or a face to go around its middle.");
                    default:
                        return bar.tool.hasPlace ? qsTr("Mirrored at the face that you clicked.") : qsTr("Click a flat face to mirror there instead.");
                    }
                }
            }
            PushButton {
                objectName: "copiesBack"
                focusPolicy: Qt.TabFocus
                text: bar.tool.hasPlace ? qsTr("Back") : qsTr("Close")
                tip: bar.tool.hasPlace ? qsTr("Goes back one step.") : ""
                onClicked: bar.tool.back()
            }
            PushButton {
                objectName: "copiesApply"
                focusPolicy: Qt.TabFocus
                text: qsTr("Apply")
                tip: qsTr("Makes the copies as they are shown.")
                need: message.text
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

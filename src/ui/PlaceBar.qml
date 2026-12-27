import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What to click for placing objects against each other, and how they should lie.
Pane {
    id: bar

    required property PlaceTool tool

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

    ColumnLayout {
        spacing: 8

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Place against")
                font.bold: true
            }
            Label {
                objectName: "placeHint"
                Layout.fillWidth: true
                Layout.minimumWidth: 260
                Layout.maximumWidth: 460
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    switch (bar.tool.step) {
                    case 0:
                        return qsTr("Click a flat face, a hole or a pin of what should move.");
                    case 1:
                        return bar.tool.isRound ? qsTr("Now click the hole or pin to bring %1 in line with.").arg(bar.tool.movingName) : qsTr("Now click the face that %1 should touch.").arg(bar.tool.movingName);
                    default:
                        return qsTr("%1 moves here.").arg(bar.tool.movingName);
                    }
                }
            }
        }

        FocusScope {
            id: numbers

            implicitWidth: numberGrid.implicitWidth
            implicitHeight: numberGrid.implicitHeight
            visible: bar.tool.step === 2

            GridLayout {
                id: numberGrid

                columns: 4
                columnSpacing: 12
                rowSpacing: 4

                PlaneField {
                    text: bar.tool.isRound ? qsTr("Move along") : qsTr("Gap")
                    fieldName: "placeGap"
                    value: bar.tool.gap / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.gap = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    text: qsTr("Turn")
                    fieldName: "placeTurn"
                    value: bar.tool.turn
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.turn = number
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    visible: !bar.tool.isRound
                    text: qsTr("Shift across")
                    fieldName: "placeShiftX"
                    value: bar.tool.shiftX / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.shiftX = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    visible: !bar.tool.isRound
                    text: qsTr("Shift up")
                    fieldName: "placeShiftY"
                    value: bar.tool.shiftY / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.shiftY = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
        }

        RowLayout {
            spacing: 8

            ComboBox {
                objectName: "lineUpBox"
                visible: bar.tool.step === 2 && !bar.tool.isRound
                focusPolicy: Qt.TabFocus
                implicitWidth: 230
                // In the order of PlaceOptions::LineUp in core/document/place.h.
                model: [qsTr("Middle on middle"), qsTr("Where I clicked"), qsTr("Only move up to the face")]
                currentIndex: bar.tool.lineUp
                onActivated: index => bar.tool.lineUp = index
                Accessible.name: qsTr("Where on the face")
            }
            CheckBox {
                objectName: "sameHeightBox"
                visible: bar.tool.step === 2 && bar.tool.isRound
                focusPolicy: Qt.TabFocus
                text: qsTr("Middle on middle")
                checked: bar.tool.linesUpHeights
                onToggled: {
                    bar.tool.linesUpHeights = checked;
                    checked = Qt.binding(() => bar.tool.linesUpHeights);
                }

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Also moves along the axis, until the middles meet")
            }
            CheckBox {
                objectName: "turnedOverBox"
                visible: bar.tool.step === 2
                focusPolicy: Qt.TabFocus
                text: bar.tool.isRound ? qsTr("Other way round") : qsTr("Same side")
                checked: bar.tool.isTurnedOver
                onToggled: {
                    bar.tool.isTurnedOver = checked;
                    checked = Qt.binding(() => bar.tool.isTurnedOver);
                }

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: bar.tool.isRound ? qsTr("Turns it end over end") : qsTr("The faces look the same way, instead of at each other")
            }
            Item {
                Layout.fillWidth: true
            }
            Button {
                objectName: "placeBack"
                focusPolicy: Qt.TabFocus
                text: bar.tool.step === 0 ? qsTr("Close") : qsTr("Back")
                onClicked: bar.tool.back()
            }
            Button {
                objectName: "placeApply"
                focusPolicy: Qt.TabFocus
                text: qsTr("Apply")
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

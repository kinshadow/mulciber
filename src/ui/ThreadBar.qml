import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The size and place of a screw thread.
Pane {
    id: bar

    required property ThreadTool tool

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
                text: qsTr("Thread")
                font.bold: true
            }
            ComboBox {
                objectName: "threadSideBox"
                focusPolicy: Qt.TabFocus
                implicitWidth: 150
                model: [qsTr("Hole for a screw"), qsTr("Screw")]
                currentIndex: bar.tool.isOutside ? 1 : 0
                onActivated: index => bar.tool.isOutside = index === 1
                Accessible.name: qsTr("What gets the thread")
            }
            ComboBox {
                objectName: "threadSizeBox"
                focusPolicy: Qt.TabFocus
                implicitWidth: 110
                model: bar.tool.sizes
                currentIndex: bar.tool.sizes.indexOf(bar.tool.size)
                displayText: bar.tool.size !== "" ? bar.tool.size : qsTr("Own size")
                onActivated: index => bar.tool.size = bar.tool.sizes[index]
                Accessible.name: qsTr("Size of the thread")
            }
            ComboBox {
                objectName: "threadEndBox"
                visible: bar.tool.hasEnd
                focusPolicy: Qt.TabFocus
                implicitWidth: 190
                // In the order of ThreadTool::End in thread_tool.h.
                model: bar.tool.isOnWall ? [qsTr("The whole wall"), qsTr("To a length")] : [qsTr("Through this wall"), qsTr("Through the object"), qsTr("To a depth")]
                currentIndex: bar.tool.isOnWall ? (bar.tool.end === 2 ? 1 : 0) : bar.tool.end
                onActivated: index => bar.tool.end = bar.tool.isOnWall && index === 1 ? 2 : index
                Accessible.name: qsTr("Where the thread ends")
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
                    text: qsTr("Width")
                    fieldName: "threadWidth"
                    length: bar.tool.width
                    onLengthEntered: length => bar.tool.width = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    text: qsTr("Pitch")
                    fieldName: "threadPitch"
                    length: bar.tool.pitch
                    onLengthEntered: length => bar.tool.pitch = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: !bar.tool.hasEnd || bar.tool.end === 2
                    text: qsTr("Length")
                    fieldName: "threadLength"
                    length: bar.tool.length
                    onLengthEntered: length => bar.tool.length = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    text: qsTr("Allowance")
                    fieldName: "threadAllowance"
                    length: bar.tool.allowance
                    onLengthEntered: length => bar.tool.allowance = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.hasPlace && !bar.tool.isOnWall
                    text: qsTr("Shift across")
                    fieldName: "threadShiftX"
                    length: bar.tool.shiftX
                    onLengthEntered: length => bar.tool.shiftX = length
                    onEscaped: bar.escaped()
                }
                LengthField {
                    visible: bar.tool.hasPlace && !bar.tool.isOnWall
                    text: qsTr("Shift up")
                    fieldName: "threadShiftY"
                    length: bar.tool.shiftY
                    onLengthEntered: length => bar.tool.shiftY = length
                    onEscaped: bar.escaped()
                }
            }
        }

        Label {
            id: message

            objectName: "threadHint"
            Layout.fillWidth: true
            Layout.preferredWidth: 260
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: bar.tool.problem !== "" ? bar.tool.problem : bar.tool.hasPlace ? bar.tool.summary : qsTr("Click the wall of a round hole or pin, or a flat face for a new one.")
        }

        RowLayout {
            spacing: 8

            TickBox {
                objectName: "threadLeftBox"
                focusPolicy: Qt.TabFocus
                text: qsTr("Left-hand")
                tip: qsTr("Turns the other way, so that it is tightened counterclockwise.")
                checked: bar.tool.isLeftHanded
                onToggled: {
                    bar.tool.isLeftHanded = checked;
                    checked = Qt.binding(() => bar.tool.isLeftHanded);
                }
            }
            TickBox {
                objectName: "threadMiddleBox"
                visible: !bar.tool.isOnWall
                focusPolicy: Qt.TabFocus
                text: qsTr("Middle of the face")
                tip: qsTr("Puts the thread in the middle of the face that you click.")
                checked: bar.tool.isInMiddle
                onToggled: {
                    bar.tool.isInMiddle = checked;
                    checked = Qt.binding(() => bar.tool.isInMiddle);
                }
            }
            Item {
                Layout.fillWidth: true
            }
            PushButton {
                objectName: "threadBack"
                focusPolicy: Qt.TabFocus
                text: bar.tool.hasPlace ? qsTr("Back") : qsTr("Close")
                tip: bar.tool.hasPlace ? qsTr("Goes back to choosing a place.") : ""
                onClicked: bar.tool.back()
            }
            PushButton {
                objectName: "threadApply"
                focusPolicy: Qt.TabFocus
                text: qsTr("Add")
                tip: qsTr("Adds the thread to the object.")
                need: message.text
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

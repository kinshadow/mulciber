pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What a click selects, and what can be done with it.
Pane {
    id: bar

    required property FaceSelectTool tool
    required property ColorTool colorTool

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

    ButtonGroup {
        id: kinds
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Select Faces")
                font.bold: true
            }
            Repeater {
                model: [qsTr("Triangle"), qsTr("Flat"), qsTr("Smooth")]

                ChoiceButton {
                    required property int index
                    required property string modelData

                    objectName: `faceKind${index}`
                    focusPolicy: Qt.TabFocus
                    text: modelData
                    tip: [qsTr("Only the triangle that you click."), qsTr("Everything around it that is in the same plane."), qsTr("Everything around it that bends no more than an angle from one triangle to the next.")][index]
                    checked: bar.tool.kind === index
                    ButtonGroup.group: kinds
                    onToggled: bar.tool.kind = index
                }
            }
            Label {
                visible: numbers.visible
                text: qsTr("up to")
            }
            FocusScope {
                id: numbers

                visible: bar.tool.kind === FaceSelectTool.Smooth
                implicitWidth: field.implicitWidth
                implicitHeight: field.implicitHeight

                NumberField {
                    id: field

                    objectName: "faceSelectAngle"
                    implicitWidth: 48
                    name: qsTr("Largest bend between triangles, in degrees")
                    value: bar.tool.angle
                    decimals: 0
                    onEntered: number => bar.tool.angle = number
                    onEscaped: bar.escaped()
                }
            }
            Label {
                visible: numbers.visible
                text: "°"
            }
        }

        RowLayout {
            visible: bar.tool.count > 0
            spacing: 8

            Label {
                text: qsTr("Color the selection")
            }
            // Projects can have many filaments.
            Flow {
                Layout.preferredWidth: Math.min(bar.colorTool.colors.length * 30, 420)
                spacing: 4

                Repeater {
                    model: bar.colorTool.colors

                    ColorSwatch {
                        required property int index
                        required property colorItem modelData

                        objectName: `faceColor${index}`
                        name: modelData.name
                        color: modelData.color
                        takesAway: index === 0
                        number: bar.colorTool.isFree ? 0 : index
                        isCurrent: false
                        onClicked: bar.tool.color(bar.colorTool, index)
                    }
                }
            }
        }

        RowLayout {
            spacing: 8

            Label {
                objectName: "faceSelectHint"
                Layout.fillWidth: true
                Layout.preferredWidth: 300
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    if (bar.tool.count > 0)
                        return qsTr("Selected: %1 triangles, %2").arg(bar.tool.count.toLocaleString(Qt.locale(), "f", 0)).arg(bar.tool.area);
                    const adding = Controls.inputTexts["select.toggle"] ?? "";
                    return adding !== "" ? qsTr("Click a face. Add or remove others with: %1").arg(adding) : qsTr("Click a face.");
                }
            }
            PushButton {
                objectName: "faceSelectClear"
                focusPolicy: Qt.TabFocus
                text: qsTr("Unselect All")
                tip: qsTr("Unselects all faces.")
                need: qsTr("No face is selected.")
                enabled: bar.tool.count > 0
                onClicked: bar.tool.clear()
            }
            PushButton {
                objectName: "faceSelectClose"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.tool.isActive = false
            }
        }
    }
}

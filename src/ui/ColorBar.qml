pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Which color is used, and what a click gives it to.
Pane {
    id: bar

    required property ColorTool tool
    required property DocumentModel document

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus || brushSize.activeFocus
    readonly property string eraserInput: Controls.inputTexts["mesh.brush_remove"] ?? ""
    readonly property string brushHint: eraserInput !== "" ? qsTr("Drag over the surface. %1 takes painting away.").arg(eraserInput) : qsTr("Drag over the surface.")
    readonly property bool hasOpenDialog: dialog.visible || listDialog.visible || listDialog.hasOpenDialog

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    ColorDialog {
        id: dialog

        title: qsTr("Choose a Color")
        onAccepted: bar.tool.chooseColor(selectedColor)
    }

    ColorListDialog {
        id: listDialog

        objectName: "colorListDialog"
        tool: bar.tool
    }

    ButtonGroup {
        id: targets
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Color")
                font.bold: true
            }
            // Projects can have many filaments.
            Flow {
                Layout.preferredWidth: Math.min(bar.tool.colors.length * 30, 420)
                spacing: 4

                Repeater {
                    model: bar.tool.colors

                    ColorSwatch {
                        required property int index
                        required property colorItem modelData

                        objectName: `color${index}`
                        name: modelData.name
                        color: modelData.color
                        takesAway: index === 0
                        number: bar.tool.isFree ? 0 : index
                        isCurrent: index === bar.tool.current
                        onClicked: bar.tool.current = index
                    }
                }
            }
            PushButton {
                objectName: "sampleColor"
                focusPolicy: Qt.TabFocus
                checkable: true
                checked: bar.tool.isSampling
                text: qsTr("Pick")
                tip: qsTr("Use the color of the place that you click next.")
                onToggled: bar.tool.isSampling = checked
            }
            PushButton {
                objectName: "otherColor"
                visible: bar.tool.isFree
                focusPolicy: Qt.TabFocus
                text: qsTr("Other…")
                tip: qsTr("Uses a color that is not in the list.")
                onClicked: dialog.open()
            }
            PushButton {
                objectName: "editColors"
                focusPolicy: Qt.TabFocus
                text: qsTr("Edit…")
                tip: bar.tool.isFree ? qsTr("Change this list of colors.") : qsTr("Change the colors of the filaments.")
                onClicked: listDialog.open()
            }
        }

        RowLayout {
            spacing: 8

            Label {
                text: bar.tool.target === ColorTool.Brush ? qsTr("Color with") : qsTr("A click colors")
            }
            Repeater {
                model: [qsTr("Object"), qsTr("Part"), qsTr("Face"), qsTr("Brush")]

                ChoiceButton {
                    required property int index
                    required property string modelData

                    objectName: `colorTarget${index}`
                    focusPolicy: Qt.TabFocus
                    text: modelData
                    tip: [qsTr("Everything of the object that is printed."), qsTr("Only the part that you click."), qsTr("Everything up to the next sharp edges."), qsTr("Where you drag over the surface.")][index]
                    checked: bar.tool.target === index
                    ButtonGroup.group: targets
                    onToggled: bar.tool.target = index
                }
            }
            Label {
                visible: numbers.visible
                text: qsTr("up to edges of")
            }
            FocusScope {
                id: numbers

                visible: bar.tool.target === ColorTool.Face
                implicitWidth: field.implicitWidth
                implicitHeight: field.implicitHeight

                NumberField {
                    id: field

                    objectName: "colorAngle"
                    implicitWidth: 48
                    name: qsTr("Edges that end a face, in degrees")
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
            FocusScope {
                id: brushSize

                visible: bar.tool.target === ColorTool.Brush
                implicitWidth: widthField.implicitWidth
                implicitHeight: widthField.implicitHeight

                PlaneField {
                    id: widthField

                    text: qsTr("Width")
                    fieldName: "paintBrushSize"
                    value: bar.tool.brushSize / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.brushSize = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
            TickBox {
                objectName: "colorKeeps"
                visible: !numbers.visible && !brushSize.visible
                focusPolicy: Qt.TabFocus
                text: qsTr("Keep painting")
                tip: qsTr("Faces that have a color of their own keep it.")
                checked: bar.tool.keepsPainting
                onToggled: bar.tool.keepsPainting = checked
            }
        }

        RowLayout {
            spacing: 8

            Label {
                objectName: "colorHint"
                Layout.fillWidth: true
                Layout.preferredWidth: 260
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    if (bar.tool.isSampling)
                        return bar.tool.sample !== "" ? bar.tool.sample : qsTr("Click the color that you want to use.");
                    return [qsTr("Click an object. All of its copies change."), qsTr("Click a part of an object."), qsTr("Click a face."), bar.brushHint][bar.tool.target];
                }
            }
            PushButton {
                objectName: "colorSelection"
                focusPolicy: Qt.TabFocus
                text: qsTr("Color Selection")
                tip: qsTr("Colors all that is selected.")
                need: qsTr("Select something first.")
                enabled: bar.document.selectedCount > 0
                onClicked: bar.tool.colorSelection()
            }
            PushButton {
                objectName: "colorClose"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.tool.isActive = false
            }
        }
    }
}

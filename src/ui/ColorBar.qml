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
    readonly property bool hasKeyboard: numbers.activeFocus
    readonly property bool hasOpenDialog: dialog.visible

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

                    AbstractButton {
                        id: swatch

                        required property int index
                        required property colorItem modelData
                        readonly property bool isCurrent: index === bar.tool.current

                        objectName: `color${index}`
                        implicitWidth: 26
                        implicitHeight: 26
                        focusPolicy: Qt.TabFocus
                        checkable: false
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.name
                        Accessible.checked: isCurrent
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: modelData.name
                        onClicked: bar.tool.current = index

                        contentItem: Item {
                            // The color isn't the only sign of what is chosen.
                            Rectangle {
                                anchors.centerIn: parent
                                visible: swatch.isCurrent
                                width: 8
                                height: 8
                                radius: 4
                                color: swatch.modelData.color.hslLightness > 0.5 || swatch.index === 0 ? "black" : "white"
                                border.color: "white"
                                border.width: swatch.index === 0 ? 1 : 0
                            }
                        }
                        background: Rectangle {
                            color: swatch.index === 0 ? bar.palette.base : swatch.modelData.color
                            border.color: swatch.isCurrent || swatch.visualFocus ? bar.palette.highlight : bar.palette.mid
                            border.width: swatch.isCurrent || swatch.visualFocus ? 3 : 1
                            radius: 3
                            clip: true

                            Rectangle {
                                anchors.centerIn: parent
                                visible: swatch.index === 0
                                width: parent.width
                                height: 2
                                rotation: -45
                                color: bar.palette.text
                            }
                        }
                    }
                }
            }
            Button {
                objectName: "otherColor"
                visible: bar.tool.isFree
                focusPolicy: Qt.TabFocus
                text: qsTr("Other…")
                onClicked: dialog.open()
            }
        }

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("A click colors")
            }
            Repeater {
                model: [qsTr("Object"), qsTr("Part"), qsTr("Face")]

                RadioButton {
                    required property int index
                    required property string modelData

                    objectName: `colorTarget${index}`
                    focusPolicy: Qt.TabFocus
                    text: modelData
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
            CheckBox {
                objectName: "colorKeeps"
                visible: !numbers.visible
                focusPolicy: Qt.TabFocus
                text: qsTr("Keep painting")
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
                text: bar.tool.problem !== "" ? bar.tool.problem : [qsTr("Click an object. All of its copies change."), qsTr("Click a part of an object."), qsTr("Click a face.")][bar.tool.target]
            }
            Button {
                objectName: "colorSelection"
                focusPolicy: Qt.TabFocus
                text: qsTr("Color Selection")
                enabled: bar.document.selectedCount > 0
                onClicked: bar.tool.colorSelection()
            }
            Button {
                objectName: "colorClose"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.tool.isActive = false
            }
        }
    }
}

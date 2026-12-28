pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The numbers for moving, turning or scaling what is selected.
Pane {
    id: bar

    required property Viewport view

    readonly property DocumentModel document: view.document

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus

    // The number of the tool, from ArrangeTool in core/view/handles.h.
    readonly property int moveTool: 0
    readonly property int rotateTool: 1

    readonly property bool usesPercent: unitBox.currentIndex === 1

    function valueOf(axis: int): double {
        if (document.selectedCount === 0)
            return 0;
        if (view.arrangeTool === moveTool)
            return (document.selectionPosition[axis] ?? 0) / UserSettings.unitMillimeters;
        if (view.arrangeTool === rotateTool)
            return 0;
        return usesPercent ? 100 : (document.selectionSize[axis] ?? 0) / UserSettings.unitMillimeters;
    }

    function use(axis: int, number: double) {
        if (view.arrangeTool === moveTool) {
            document.moveSelectionTo(axis, number * UserSettings.unitMillimeters);
        } else if (view.arrangeTool === rotateTool) {
            document.rotateSelection(axis, number);
        } else {
            const old = valueOf(axis);
            if (old > 0)
                document.scaleSelection(axis, number / old, view.proportional);
        }
    }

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
                // As wide as the longest one, so that the fields stay where they are.
                Layout.preferredWidth: Math.max(implicitWidth, 60)
                font.bold: true
                text: bar.view.arrangeTool === bar.moveTool ? qsTr("Position") : bar.view.arrangeTool === bar.rotateTool ? qsTr("Turn by") : qsTr("Size")
            }

            FocusScope {
                id: numbers

                implicitWidth: row.implicitWidth
                implicitHeight: row.implicitHeight

                RowLayout {
                    id: row

                    spacing: 8

                    Repeater {
                        model: ["X", "Y", "Z"]

                        RowLayout {
                            id: axisRow

                            required property string modelData
                            required property int index

                            spacing: 4

                            Label {
                                text: axisRow.modelData
                            }
                            NumberField {
                                objectName: "number" + axisRow.modelData
                                name: axisRow.modelData
                                value: bar.valueOf(axisRow.index)
                                decimals: bar.view.arrangeTool === bar.rotateTool || (bar.view.arrangeTool !== bar.moveTool && bar.usesPercent) ? 1 : UserSettings.unitDecimals
                                onEntered: number => bar.use(axisRow.index, number)
                                onEscaped: bar.view.forceActiveFocus()
                            }
                        }
                    }
                }
            }

            Label {
                visible: !unitBox.visible
                text: bar.view.arrangeTool === bar.rotateTool ? "°" : UserSettings.unitName
            }
            ComboBox {
                id: unitBox

                objectName: "scaleUnitBox"
                visible: bar.view.arrangeTool > bar.rotateTool
                implicitWidth: 72
                model: [UserSettings.unitName, "%"]
                Accessible.name: qsTr("Unit")
            }
            Label {
                objectName: "zeroLabel"
                visible: bar.view.arrangeTool === bar.moveTool
                text: bar.document.hasWorkPlane ? qsTr("from the work plane") : bar.document.measuresFromOrigin ? qsTr("from the origin") : qsTr("from the plate's corner")
            }
            CheckBox {
                objectName: "proportionalBox"
                visible: unitBox.visible
                text: qsTr("Keep proportions")
                checked: bar.view.proportional
                onToggled: bar.view.proportional = checked
            }
        }

        RowLayout {
            spacing: 8

            Label {
                visible: pivotBox.visible
                text: qsTr("Around")
            }
            ComboBox {
                id: pivotBox

                objectName: "pivotBox"
                visible: bar.view.arrangeTool !== bar.moveTool
                implicitWidth: 180
                // In the order of Pivot in core/document/arrange.h.
                model: [qsTr("Middle of selection"), qsTr("Middle of each object"), qsTr("A point…")]
                currentIndex: bar.document.pivot
                onActivated: index => {
                    if (index === 2)
                        bar.view.trigger("arrange.place_pivot");
                    else
                        bar.document.pivot = index;
                    // Stays at the old one until a point is clicked.
                    currentIndex = Qt.binding(() => bar.document.pivot);
                }
                Accessible.name: qsTr("Turn and scale around")
            }
            Label {
                text: qsTr("Along")
            }
            ComboBox {
                objectName: "axesBox"
                implicitWidth: 140
                model: [bar.document.hasWorkPlane ? qsTr("Work plane's axes") : bar.document.measuresFromOrigin ? qsTr("World axes") : qsTr("Plate's axes"), qsTr("Object's axes")]
                onModelChanged: currentIndex = Qt.binding(() => bar.document.usesObjectAxes ? 1 : 0)
                currentIndex: bar.document.usesObjectAxes ? 1 : 0
                onActivated: index => bar.document.usesObjectAxes = index === 1
                Accessible.name: qsTr("Axes")
            }
            Item {
                Layout.fillWidth: true
            }
            Button {
                objectName: "alignButton"
                visible: bar.document.selectedCount > 1
                text: qsTr("Align")
                highlighted: alignMenu.visible
                onClicked: alignMenu.popup(this, 0, -alignMenu.height)

                ToolTip.visible: hovered && !alignMenu.visible
                ToolTip.delay: 600
                ToolTip.text: qsTr("Line up with the object that was selected first, or make equal gaps")

                AlignMenu {
                    id: alignMenu

                    objectName: "alignButtonMenu"
                    view: bar.view
                }
            }
            Button {
                objectName: "settleButton"
                text: qsTr("Settle")
                onClicked: bar.document.settleSelection()

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: Controls.withInput(qsTr("Put each selected object on the plate"), Controls.inputTexts["arrange.settle"])
            }
            Button {
                objectName: "layFaceButton"
                text: qsTr("Lay Face")
                highlighted: bar.view.picking === 1
                onClicked: bar.view.trigger("arrange.lay_face")

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: Controls.withInput(qsTr("Choose a face that will lie on the plate"), Controls.inputTexts["arrange.lay_face"])
            }
        }
    }
}

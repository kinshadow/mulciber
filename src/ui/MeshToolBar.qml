pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Takes the place of the main toolbar while a mesh is edited (AE1). Its color shows that the mode is on.
ToolBar {
    id: bar

    required property Viewport view
    required property MeshEditTool tool
    required property MeshChangeTool changeTool
    required property DocumentModel document

    readonly property bool canSelect: tool.isEditing && !tool.isWorking
    readonly property bool hasSelection: canSelect && tool.count > 0
    readonly property string needsPart: qsTr("Click a part first.")
    readonly property string needsSelection: qsTr("Select something in the mesh first.")

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus

    // The action with this ID is wanted.
    signal actionChosen(string actionId)
    // The user is done with the keyboard here.
    signal escaped

    component Tool: IconButton {
        objectName: "meshTool:" + actionId
        need: bar.tool.isEditing ? bar.needsSelection : bar.needsPart
        usable: bar.hasSelection
        onChosen: bar.actionChosen(actionId)
    }

    component Gap: ToolSeparator {
        horizontalPadding: 2
    }

    function reachesOf(kind: int): list<int> {
        switch (kind) {
        case MeshEditTool.Triangles:
            return [MeshEditTool.One, MeshEditTool.Flat, MeshEditTool.Smooth, MeshEditTool.Brush];
        case MeshEditTool.Edges:
            return [MeshEditTool.One, MeshEditTool.Loop, MeshEditTool.Brush];
        default:
            return [MeshEditTool.One, MeshEditTool.Brush];
        }
    }

    padding: 2

    ButtonGroup {
        id: reaches
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 2

        Rectangle {
            objectName: "meshModeSign"
            Layout.fillWidth: true
            implicitHeight: signRow.implicitHeight + 4
            radius: 3
            color: bar.palette.highlight

            RowLayout {
                id: signRow

                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 4
                spacing: 8

                Label {
                    objectName: "meshModeTitle"
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    font.bold: true
                    color: bar.palette.highlightedText
                    text: bar.tool.name !== "" ? qsTr("Editing mesh: %1").arg(bar.tool.name) : qsTr("Click the part whose mesh you want to edit.")
                }
                Label {
                    objectName: "meshModeText"
                    textFormat: Text.PlainText
                    color: bar.palette.highlightedText
                    text: {
                        if (bar.tool.problem !== "")
                            return bar.tool.problem;
                        if (!bar.tool.isEditing)
                            return "";
                        if (bar.tool.isWorking)
                            return qsTr("Working…");
                        if (bar.tool.summary !== "")
                            return qsTr("Selected: %1").arg(bar.tool.summary);
                        const sweep = Controls.inputTexts["mesh.brush_add"] ?? "";
                        if (bar.tool.reach === MeshEditTool.Brush && sweep !== "")
                            return qsTr("Sweep over the surface: %1").arg(sweep);
                        const box = Controls.inputTexts["select.box"] ?? "";
                        if (bar.tool.hasLasso && box !== "")
                            return qsTr("Click something, or draw a line around it: %1").arg(box);
                        return box !== "" ? qsTr("Click something, or put a box around it: %1").arg(box) : qsTr("Click something.");
                    }
                }
                Tool {
                    actionId: "edit.undo"
                    text: qsTr("Undo")
                    isLow: true
                    isBare: true
                    palette.windowText: bar.palette.highlightedText
                    usable: bar.tool.canUndoSelecting || bar.document.undoName !== ""
                    need: qsTr("Nothing was changed yet.")
                }
                Tool {
                    actionId: "edit.redo"
                    text: qsTr("Redo")
                    isLow: true
                    isBare: true
                    palette.windowText: bar.palette.highlightedText
                    usable: bar.tool.canRedoSelecting || bar.document.redoName !== ""
                    need: qsTr("Nothing was taken back.")
                }
                PushButton {
                    objectName: "meshModeDone"
                    focusPolicy: Qt.TabFocus
                    text: bar.tool.isEditing ? qsTr("Done") : qsTr("Cancel")
                    tip: bar.tool.isEditing ? qsTr("Checks the part, and goes back to whole objects.") : ""
                    onClicked: bar.tool.isEditing ? bar.actionChosen("mesh.leave") : bar.tool.isActive = false
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: 1

            Frame {
                padding: 1

                Row {
                    spacing: 1

                    Repeater {
                        // In the order of MeshEditTool.Kind.
                        model: [["mesh.vertices", qsTr("Vertices")], ["mesh.edges", qsTr("Edges")], ["mesh.triangles", qsTr("Triangles")], ["mesh.shells", qsTr("Shells")]]

                        Tool {
                            required property var modelData
                            required property int index

                            actionId: modelData[0]
                            text: modelData[1]
                            isToggle: true
                            isOn: bar.tool.kind === index
                            usable: bar.tool.isEditing
                        }
                    }
                }
            }
            Gap {
                height: 50
            }
            // What is taken together.
            Row {
                height: 50
                spacing: 6

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    // Without it, all fits in one row of the smallest window.
                    visible: bar.width > 1060
                    text: qsTr("Select:")
                }
                Repeater {
                    model: [
                        {
                            reach: MeshEditTool.One,
                            text: qsTr("One"),
                            tip: qsTr("Only what you click.")
                        },
                        {
                            reach: MeshEditTool.Flat,
                            text: qsTr("Flat"),
                            tip: qsTr("Everything around it that is in the same plane.")
                        },
                        {
                            reach: MeshEditTool.Smooth,
                            text: qsTr("Smooth"),
                            tip: qsTr("Everything around it that bends no more than an angle from one triangle to the next.")
                        },
                        {
                            reach: MeshEditTool.Loop,
                            text: qsTr("Loop"),
                            tip: qsTr("The whole outline of a hole, or a sharp edge up to the next corner.")
                        },
                        {
                            reach: MeshEditTool.Brush,
                            text: qsTr("Brush"),
                            tip: qsTr("Everything that you sweep over with the button held: %1. To unselect: %2. For another size: %3.").arg(Controls.inputTexts["mesh.brush_add"] ?? "–").arg(Controls.inputTexts["mesh.brush_remove"] ?? "–").arg(Controls.inputTexts["mesh.brush_size"] ?? "–")
                        }
                    ].filter(item => bar.reachesOf(bar.tool.kind).includes(item.reach))

                    ChoiceButton {
                        required property var modelData

                        objectName: `meshReach${modelData.reach}`
                        anchors.verticalCenter: parent?.verticalCenter
                        focusPolicy: Qt.TabFocus
                        text: modelData.text
                        tip: modelData.tip
                        need: bar.needsPart
                        enabled: bar.tool.isEditing
                        checked: bar.tool.reach === modelData.reach
                        ButtonGroup.group: reaches
                        onToggled: bar.tool.reach = modelData.reach
                    }
                }
                FocusScope {
                    id: numbers

                    anchors.verticalCenter: parent.verticalCenter
                    visible: bar.tool.reach === MeshEditTool.Smooth || isForBrush
                    readonly property bool isForBrush: bar.tool.reach === MeshEditTool.Brush

                    implicitWidth: field.implicitWidth
                    implicitHeight: field.implicitHeight

                    NumberField {
                        id: field

                        objectName: "meshReachAngle"
                        implicitWidth: 48
                        name: numbers.isForBrush ? qsTr("Size of the brush in the view") : qsTr("Largest bend between triangles, in degrees")
                        value: numbers.isForBrush ? bar.tool.brushSize : bar.tool.angle
                        decimals: 0
                        onEntered: number => {
                            if (numbers.isForBrush)
                                bar.tool.brushSize = number;
                            else
                                bar.tool.angle = number;
                        }
                        onEscaped: bar.escaped()
                    }
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: numbers.visible && !numbers.isForBrush
                    text: "°"
                }
            }
            Gap {
                height: 50
            }
            Column {
                height: 50

                TickBox {
                    objectName: "meshKeepAdding"
                    height: 25
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Keep Adding")
                    tip: qsTr("What you click or put in a box or a lasso is added to the selection. The brush always adds.")
                    checked: bar.tool.isAdding
                    onToggled: bar.tool.isAdding = checked
                }
                TickBox {
                    objectName: "meshTakesHidden"
                    height: 25
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Hidden Too")
                    tip: qsTr("A box, a lasso or the brush also selects what is behind the surface.")
                    checked: bar.tool.takesHidden
                    onToggled: bar.tool.takesHidden = checked
                }
            }
            Tool {
                actionId: "mesh.lasso"
                text: qsTr("Lasso")
                isToggle: true
                isOn: bar.tool.hasLasso
                need: bar.needsPart
                usable: bar.tool.isEditing
            }
            Gap {
                height: 50
            }
            Tool {
                actionId: "mesh.grow"
                text: qsTr("Grow")
                usable: bar.hasSelection && bar.tool.kind !== MeshEditTool.Shells
            }
            Tool {
                actionId: "mesh.shrink"
                text: qsTr("Shrink")
                usable: bar.hasSelection && bar.tool.kind !== MeshEditTool.Shells
            }
            Tool {
                actionId: "mesh.connected"
                text: qsTr("Connected")
                usable: bar.hasSelection && bar.tool.kind !== MeshEditTool.Shells
            }
            Tool {
                actionId: "select.invert"
                text: qsTr("Invert")
                usable: bar.canSelect
            }
            Gap {
                height: 50
            }
            Repeater {
                // In the order of MeshChangeTool.Mode, after Off.
                model: [["arrange.move", qsTr("Move")], ["arrange.rotate", qsTr("Rotate")], ["arrange.scale", qsTr("Scale")], ["mesh.extrude", qsTr("Extrude")]]

                Tool {
                    required property var modelData
                    required property int index

                    actionId: modelData[0]
                    text: modelData[1]
                    isToggle: true
                    isOn: bar.changeTool.mode === index + 1
                    need: bar.needsPart
                    usable: bar.tool.isEditing
                }
            }
            Gap {
                height: 50
            }
            Repeater {
                // In the order of MeshChangeTool.Mode, after Extrude.
                model: [["mesh.line_up", qsTr("Line Up")], ["mesh.merge", qsTr("Merge")], ["mesh.add_faces", qsTr("Add Faces")], ["mesh.divide", qsTr("Divide")], ["mesh.remesh", qsTr("Remesh")], ["mesh.simplify", qsTr("Simplify")], ["mesh.smooth", qsTr("Smooth")]]

                Tool {
                    required property var modelData
                    required property int index

                    actionId: modelData[0]
                    text: modelData[1]
                    isToggle: true
                    isOn: bar.changeTool.mode === MeshChangeTool.LineUp + index
                    usable: bar.hasSelection || isOn
                }
            }
            Gap {
                height: 50
            }
            Tool {
                actionId: "mesh.thicken"
                text: qsTr("Thicken")
                isToggle: true
                isOn: bar.changeTool.mode === MeshChangeTool.Thicken
                // With nothing selected, it takes all shells that are open.
                need: bar.needsPart
                usable: bar.canSelect || isOn
            }
            Tool {
                actionId: "mesh.wrap"
                text: qsTr("Rebuild")
                isToggle: true
                isOn: bar.changeTool.mode === MeshChangeTool.Wrap
                // With nothing selected, it takes the whole part.
                need: bar.needsPart
                usable: bar.canSelect || isOn
            }
            Tool {
                actionId: "mesh.repair"
                text: qsTr("Repair")
                need: bar.needsPart
                usable: bar.tool.isEditing
                menu: repairMenu

                MeshRepairMenu {
                    id: repairMenu

                    objectName: "toolRepairMenu"
                    view: bar.view
                    isEditing: bar.tool.isEditing
                }
            }
            Gap {
                height: 50
            }
            Tool {
                actionId: "mesh.extract"
                text: qsTr("Extract…")
            }
            Tool {
                actionId: "edit.delete"
                text: qsTr("Delete")
            }
        }
    }
}

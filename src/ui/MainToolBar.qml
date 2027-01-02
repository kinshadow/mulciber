pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The commands that are used most, on tabs. All of them are in the menus as well.
ToolBar {
    id: bar

    required property Viewport view
    required property DocumentModel document
    required property bool sectionIsOn
    required property bool measureIsOn
    required property bool placeIsOn
    required property bool screwIsOn
    required property bool faceIsOn
    required property bool colorIsOn
    required property bool paintBrushIsOn
    required property bool faceSelectIsOn
    required property bool hollowIsOn
    required property bool simplifyIsOn
    required property bool pluginToolIsOn
    required property bool smoothIsOn
    required property bool offsetIsOn
    required property bool edgeIsOn
    required property bool threadIsOn
    required property bool thickenIsOn
    required property bool extrudeIsOn
    required property bool copiesIsOn
    required property bool workPlaneIsOn
    required property bool textIsOn
    required property bool outlineIsOn
    required property bool canUndo
    required property bool canRedo
    required property bool fitIsOn
    required property bool balanceIsOn
    required property bool overhangsAreOn
    required property bool thinWallsAreOn
    // For those of the window.
    required property bool canSave
    required property bool canOpenInSlicer
    required property bool isDark
    required property bool showsObjectList

    property alias currentTab: tabs.currentIndex

    readonly property bool hasObjects: view.visible && document.objectCount > 0
    readonly property bool hasSelection: view.visible && document.selectedCount > 0
    readonly property bool hasSeveral: view.visible && document.selectedCount > 1

    readonly property string needsView: qsTr("This needs the 3D view, which can't be shown on this computer.")
    readonly property string needsObject: qsTr("Insert or open something first.")
    readonly property string needsSelection: qsTr("Select something first.")
    readonly property string needsSeveral: qsTr("Select two or more objects.")
    readonly property string needsPlates: qsTr("There are no plates in design mode.")

    // The IDs of the actions for shapes, without what comes before the point.
    readonly property var shapes: [["box", qsTr("Box")], ["cylinder", qsTr("Cylinder")], ["cone", qsTr("Cone")], ["pyramid", qsTr("Pyramid")], ["sphere", qsTr("Sphere")], ["wedge", qsTr("Wedge")], ["hexagonal_prism", qsTr("Prism")], ["tetrahedron", qsTr("Tetrahedron")], ["torus", qsTr("Torus")], ["tube", qsTr("Tube")]]

    // The action with this ID is wanted.
    signal actionChosen(string actionId)

    component Tool: IconButton {
        objectName: "tool:" + actionId
        need: bar.needsView
        onChosen: bar.actionChosen(actionId)
        onHasFocusChanged: if (hasFocus)
            bar.show(this)
    }

    component LowTool: IconButton {
        objectName: "tool:" + actionId
        isLow: true
        onChosen: bar.actionChosen(actionId)
    }

    component Gap: ToolSeparator {
        horizontalPadding: 2
    }

    // Of these, one is on.
    component Choice: Frame {
        padding: 1
    }

    // Goes to what the keyboard has reached.
    function show(item: Item) {
        const left = item.mapToItem(scroller.contentItem, 0, 0).x;
        scroller.contentX = Math.max(0, Math.min(left, Math.max(scroller.contentX, left + item.width - scroller.width)));
    }

    function scrollBy(distance: double) {
        scroller.contentX = Math.max(0, Math.min(scroller.contentX + distance, scroller.contentWidth - scroller.width));
    }

    padding: 2

    ColumnLayout {
        anchors.fill: parent
        spacing: 2

        RowLayout {
            id: upper

            // Then the tools at the right have no names. The rest is what doesn't change.
            readonly property bool isTooNarrow: openTool.fullWidth + saveTool.fullWidth + tabs.implicitWidth + undoTool.fullWidth + redoTool.fullWidth + duplicateTool.fullWidth + deleteTool.fullWidth + 150 > bar.width

            // Otherwise the lower row becomes as wide as this one needs to be.
            Layout.minimumWidth: 0
            spacing: 2

            LowTool {
                id: openTool

                actionId: "file.open"
                text: qsTr("Open")
            }
            LowTool {
                id: saveTool

                actionId: "file.save"
                text: qsTr("Save")
                usable: bar.canSave
                need: qsTr("Insert or open something first.")
            }
            LowTool {
                actionId: "file.open_in_slicer"
                text: qsTr("Open in %1").arg(Slicer.name)
                isBare: true
                usable: bar.canOpenInSlicer
                need: qsTr("Insert or open something first.")
            }
            Gap {}
            TabBar {
                id: tabs

                objectName: "toolTabs"

                Repeater {
                    // Each has the name of a menu, and some of what is in it.
                    model: [qsTr("Insert"), qsTr("Arrange"), qsTr("Combine"), qsTr("Modify"), qsTr("Paint"), qsTr("Check"), qsTr("View")]

                    TabButton {
                        required property string modelData

                        text: modelData
                        width: Math.max(80, implicitWidth)
                    }
                }
            }
            Item {
                Layout.fillWidth: true
            }
            LowTool {
                id: undoTool

                actionId: "edit.undo"
                text: qsTr("Undo")
                isBare: upper.isTooNarrow
                usable: bar.canUndo
                need: qsTr("Nothing was changed yet.")
            }
            LowTool {
                id: redoTool

                actionId: "edit.redo"
                text: qsTr("Redo")
                isBare: upper.isTooNarrow
                usable: bar.canRedo
                need: qsTr("Nothing was taken back.")
            }
            LowTool {
                id: duplicateTool

                actionId: "edit.duplicate"
                text: qsTr("Duplicate")
                isBare: upper.isTooNarrow
                usable: bar.hasSelection
                need: bar.needsSelection
            }
            LowTool {
                id: deleteTool

                actionId: "edit.delete"
                text: qsTr("Delete")
                isBare: upper.isTooNarrow
                usable: bar.hasSelection
                need: bar.needsSelection
            }
            Gap {}
            LowTool {
                actionId: "view.dark_for_now"
                text: qsTr("Dark for Now")
                isBare: true
                isToggle: true
                isOn: bar.isDark
            }
            LowTool {
                actionId: "view.show_object_list"
                text: qsTr("Object List")
                isBare: true
                isToggle: true
                isOn: bar.showsObjectList
            }
        }

        RowLayout {
            id: lower

            readonly property bool isTooNarrow: scroller.contentWidth > width

            spacing: 0

            ActionButton {
                objectName: "scrollToolsLeft"
                Layout.fillHeight: true
                visible: lower.isTooNarrow
                enabled: !scroller.atXBeginning
                focusPolicy: Qt.NoFocus
                text: "‹"
                tip: qsTr("Shows more tools on the left.")
                need: qsTr("There are no more on this side.")
                Accessible.name: qsTr("More tools on the left")
                onClicked: bar.scrollBy(-scroller.width / 2)
            }
            Flickable {
                id: scroller

                readonly property Item page: pages.children[tabs.currentIndex] as Item

                Layout.fillWidth: true
                implicitHeight: pages.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.HorizontalFlick
                contentWidth: page?.implicitWidth ?? 0
                contentHeight: pages.height
                onPageChanged: contentX = 0

                Item {
                    id: pages

                    // The same on all tabs.
                    height: arrangePage.implicitHeight

                    RowLayout {
                        id: insertPage

                        height: pages.height
                        visible: tabs.currentIndex === 0
                        spacing: 1

                        Tool {
                            actionId: "file.add"
                            text: qsTr("Add Files")
                        }
                        Gap {}
                        Repeater {
                            model: bar.shapes

                            Tool {
                                required property var modelData

                                actionId: "insert." + modelData[0]
                                text: modelData[1]
                                usable: bar.view.visible
                            }
                        }
                        Gap {}
                        Tool {
                            actionId: "insert.text"
                            text: qsTr("Text")
                            usable: bar.view.visible
                        }
                        Tool {
                            actionId: "insert.text_on_face"
                            text: qsTr("Text on Face")
                            isToggle: true
                            isOn: bar.textIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "insert.outline"
                            text: qsTr("Outline")
                            isToggle: true
                            isOn: bar.outlineIsOn
                            usable: bar.view.visible
                        }
                        Gap {}
                        Tool {
                            actionId: "insert.screw_hole"
                            text: qsTr("Screw Hole")
                            isToggle: true
                            isOn: bar.screwIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "holes"
                            text: qsTr("Hole")
                            usable: bar.view.visible && bar.document.canInsertHole
                            need: qsTr("Select one object first.")
                            menu: holeMenu

                            ActionMenu {
                                id: holeMenu

                                objectName: "toolHoleMenu"

                                Instantiator {
                                    model: bar.shapes
                                    onObjectAdded: (index, object) => holeMenu.insertItem(index, object as MenuItem)
                                    onObjectRemoved: (index, object) => holeMenu.removeItem(object as MenuItem)

                                    delegate: ActionItem {
                                        required property var modelData

                                        actionId: "insert.hole_" + modelData[0]
                                        text: modelData[1]
                                        onTriggered: bar.actionChosen(actionId)
                                    }
                                }
                            }
                        }
                        Gap {}
                        Tool {
                            actionId: "edit.copies"
                            text: qsTr("Copies")
                            isToggle: true
                            isOn: bar.copiesIsOn
                            usable: bar.hasSelection
                            need: bar.needsSelection
                        }
                    }

                    RowLayout {
                        id: arrangePage

                        visible: tabs.currentIndex === 1
                        spacing: 1

                        Choice {
                            RowLayout {
                                spacing: 1

                                Repeater {
                                    // In the order of ArrangeTool in core/view/handles.h.
                                    model: [["arrange.move", qsTr("Move")], ["arrange.rotate", qsTr("Rotate")], ["arrange.scale", qsTr("Scale")]]

                                    Tool {
                                        required property var modelData
                                        required property int index

                                        actionId: modelData[0]
                                        text: modelData[1]
                                        isToggle: true
                                        isOn: bar.view.arrangeTool === index
                                        usable: bar.view.visible
                                    }
                                }
                            }
                        }
                        Tool {
                            actionId: "mirror"
                            text: qsTr("Mirror")
                            usable: bar.hasSelection
                            need: bar.needsSelection
                            menu: mirrorMenu

                            ActionMenu {
                                id: mirrorMenu

                                objectName: "toolMirrorMenu"

                                ActionItem {
                                    actionId: "arrange.mirror_x"
                                    text: qsTr("Left to Right (&X)")
                                    onTriggered: bar.actionChosen(actionId)
                                }
                                ActionItem {
                                    actionId: "arrange.mirror_y"
                                    text: qsTr("Front to Back (&Y)")
                                    onTriggered: bar.actionChosen(actionId)
                                }
                                ActionItem {
                                    actionId: "arrange.mirror_z"
                                    text: qsTr("Top to Bottom (&Z)")
                                    onTriggered: bar.actionChosen(actionId)
                                }
                            }
                        }
                        Gap {}
                        Tool {
                            actionId: "arrange.settle"
                            text: qsTr("Settle")
                            usable: bar.hasSelection
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "arrange.lay_face"
                            text: qsTr("Lay Face")
                            isToggle: true
                            isOn: bar.view.picking === 1
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "arrange.place_against"
                            text: qsTr("Place Against")
                            isToggle: true
                            isOn: bar.placeIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "push"
                            text: qsTr("Push Together")
                            usable: bar.hasSelection
                            need: bar.needsSelection
                            menu: pushMenu

                            PushMenu {
                                id: pushMenu

                                objectName: "toolPushMenu"
                                view: bar.view
                            }
                        }
                        Tool {
                            actionId: "align"
                            text: qsTr("Align")
                            usable: bar.hasSeveral
                            need: bar.needsSeveral
                            menu: alignMenu

                            AlignMenu {
                                id: alignMenu

                                objectName: "toolAlignMenu"
                                view: bar.view
                            }
                        }
                        Gap {}
                        Tool {
                            actionId: "arrange.snap_to_objects"
                            text: qsTr("Snap to Objects")
                            isToggle: true
                            isOn: UserSettings.snapsToObjects
                            usable: bar.view.visible
                        }
                        Tool {
                            actionId: "arrange.snap_to_grid"
                            text: qsTr("Snap to Grid")
                            isToggle: true
                            isOn: UserSettings.snapsToGrid
                            usable: bar.view.visible
                        }
                        Tool {
                            actionId: "view.work_plane"
                            text: qsTr("Work Plane")
                            isToggle: true
                            isOn: bar.workPlaneIsOn
                            usable: bar.view.visible
                        }
                        Gap {}
                        Tool {
                            actionId: "arrange.on_plates"
                            text: qsTr("Auto-Arrange")
                            usable: bar.hasObjects && !UserSettings.designMode
                            need: UserSettings.designMode ? bar.needsPlates : bar.needsObject
                        }
                    }

                    RowLayout {
                        id: combinePage

                        height: pages.height
                        visible: tabs.currentIndex === 2
                        spacing: 1

                        Tool {
                            actionId: "edit.merge"
                            text: qsTr("Merge")
                            usable: bar.hasSeveral
                            need: bar.needsSeveral
                        }
                        Tool {
                            actionId: "edit.join"
                            text: qsTr("Join Touching")
                            usable: bar.hasSeveral
                            need: bar.needsSeveral
                        }
                        Gap {}
                        Tool {
                            actionId: "edit.subtract"
                            text: qsTr("Subtract")
                            usable: bar.hasSeveral
                            need: bar.needsSeveral
                        }
                        Tool {
                            actionId: "edit.subtract_from_all"
                            text: qsTr("Subtract from All")
                            usable: bar.hasSelection
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "edit.intersect"
                            text: qsTr("Intersect")
                            usable: bar.hasSeveral
                            need: bar.needsSeveral
                        }
                        Tool {
                            actionId: "edit.cut_holes"
                            text: qsTr("Cut Holes")
                            usable: bar.view.visible && bar.document.hasHoles
                            need: qsTr("Select an object that has holes as parts.")
                        }
                        Gap {}
                        Tool {
                            actionId: "edit.group"
                            text: qsTr("Group")
                            usable: bar.hasSeveral
                            need: bar.needsSeveral
                        }
                        Tool {
                            actionId: "edit.ungroup"
                            text: qsTr("Ungroup")
                            usable: bar.view.visible && bar.document.canUngroup
                            need: qsTr("Select a group first.")
                        }
                        Tool {
                            actionId: "edit.separate"
                            text: qsTr("Separate Pieces")
                            usable: bar.hasSelection
                            need: bar.needsSelection
                        }
                    }

                    RowLayout {
                        id: modifyPage

                        height: pages.height
                        visible: tabs.currentIndex === 3
                        spacing: 1

                        Tool {
                            actionId: "edit.split"
                            text: qsTr("Split")
                            usable: bar.hasSelection
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "edit.move_face"
                            text: qsTr("Move Face")
                            isToggle: true
                            isOn: bar.faceIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "edit.round_edges"
                            text: qsTr("Round Edges")
                            isToggle: true
                            isOn: bar.edgeIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "edit.thread"
                            text: qsTr("Thread")
                            isToggle: true
                            isOn: bar.threadIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "edit.extrude_down"
                            text: qsTr("Extrude Down")
                            isToggle: true
                            isOn: bar.extrudeIsOn
                            usable: bar.hasSelection || bar.extrudeIsOn
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "edit.hollow"
                            text: qsTr("Hollow")
                            isToggle: true
                            isOn: bar.hollowIsOn
                            usable: bar.hasSelection || bar.hollowIsOn
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "edit.thicken"
                            text: qsTr("Thicken")
                            isToggle: true
                            isOn: bar.thickenIsOn
                            usable: bar.hasSelection || bar.thickenIsOn
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "edit.offset"
                            text: qsTr("Grow or Shrink")
                            isToggle: true
                            isOn: bar.offsetIsOn
                            usable: bar.hasSelection || bar.offsetIsOn
                            need: bar.needsSelection
                        }
                        Gap {}
                        Tool {
                            actionId: "edit.simplify"
                            text: qsTr("Simplify")
                            isToggle: true
                            isOn: bar.simplifyIsOn
                            usable: bar.hasSelection || bar.simplifyIsOn
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "edit.smooth"
                            text: qsTr("Smooth Surface")
                            isToggle: true
                            isOn: bar.smoothIsOn
                            usable: bar.hasSelection || bar.smoothIsOn
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "edit.repair"
                            text: qsTr("Repair")
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "edit.mesh"
                            text: qsTr("Edit Mesh")
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Gap {
                            visible: pluginTools.visible
                        }
                        Tool {
                            id: pluginTools

                            actionId: "plugin_tools"
                            text: qsTr("Plugin Tools")
                            visible: Plugins.tools.length > 0
                            isToggle: true
                            isOn: bar.pluginToolIsOn
                            usable: bar.view.visible
                            menu: pluginMenu

                            PluginMenu {
                                id: pluginMenu

                                objectName: "toolPluginMenu"
                                hasSelection: bar.hasSelection
                                onActionChosen: id => bar.actionChosen(id)
                            }
                        }
                    }

                    RowLayout {
                        height: pages.height
                        visible: tabs.currentIndex === 4
                        spacing: 1

                        Tool {
                            actionId: "edit.paint_brush"
                            text: qsTr("Brush")
                            isToggle: true
                            isOn: bar.paintBrushIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "edit.color"
                            text: qsTr("Color")
                            isToggle: true
                            isOn: bar.colorIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Gap {}
                        Tool {
                            actionId: "select.faces"
                            text: qsTr("Select Faces")
                            isToggle: true
                            isOn: bar.faceSelectIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                    }

                    RowLayout {
                        id: checkPage

                        height: pages.height
                        visible: tabs.currentIndex === 5
                        spacing: 1

                        Tool {
                            actionId: "view.measure"
                            text: qsTr("Measure")
                            isToggle: true
                            isOn: bar.measureIsOn
                            usable: bar.view.visible
                        }
                        Tool {
                            actionId: "view.dimensions"
                            text: qsTr("Dimensions")
                            isToggle: true
                            isOn: UserSettings.showDimensions
                            usable: bar.view.visible
                        }
                        Tool {
                            actionId: "view.section"
                            text: qsTr("Section")
                            isToggle: true
                            isOn: bar.sectionIsOn
                            usable: bar.view.visible
                        }
                        Gap {}
                        Tool {
                            actionId: "view.overhangs"
                            text: qsTr("Overhangs")
                            isToggle: true
                            isOn: bar.overhangsAreOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "view.thin_walls"
                            text: qsTr("Thin Walls")
                            isToggle: true
                            isOn: bar.thinWallsAreOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "view.check_fit"
                            text: qsTr("Check Fit")
                            isToggle: true
                            isOn: bar.fitIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "view.balance"
                            text: qsTr("Center of Mass")
                            isToggle: true
                            isOn: bar.balanceIsOn
                            usable: bar.hasObjects
                            need: bar.needsObject
                        }
                        Tool {
                            actionId: "view.show_faults"
                            text: qsTr("Faults")
                            isToggle: true
                            isOn: UserSettings.showFaults
                            usable: bar.view.visible
                        }
                    }

                    RowLayout {
                        id: viewPage

                        height: pages.height
                        visible: tabs.currentIndex === 6
                        spacing: 1

                        Tool {
                            actionId: "view.zoom_to_fit"
                            text: qsTr("Zoom to Fit")
                            usable: bar.view.visible
                        }
                        Tool {
                            actionId: "view.zoom_to_selection"
                            text: qsTr("Zoom to Selection")
                            usable: bar.hasSelection
                            need: bar.needsSelection
                        }
                        Gap {}
                        Choice {
                            RowLayout {
                                spacing: 1

                                Repeater {
                                    // In the order of ViewStyle in core/profile/settings.h.
                                    model: [["view.shaded", qsTr("Shaded")], ["view.edges", qsTr("Edges")], ["view.wireframe", qsTr("Wireframe")], ["view.xray", qsTr("X-Ray")]]

                                    Tool {
                                        required property var modelData
                                        required property int index

                                        actionId: modelData[0]
                                        text: modelData[1]
                                        isToggle: true
                                        isOn: UserSettings.viewStyle === index
                                        usable: bar.view.visible
                                    }
                                }
                            }
                        }
                        Tool {
                            actionId: "view.smooth_shading"
                            text: qsTr("Smooth Shading")
                            isToggle: true
                            isOn: UserSettings.smoothShading
                            usable: bar.view.visible
                        }
                        Gap {}
                        Choice {
                            RowLayout {
                                spacing: 1

                                Repeater {
                                    model: [["perspective", qsTr("Perspective")], ["orthographic", qsTr("Orthographic")]]

                                    IconButton {
                                        required property var modelData
                                        required property int index

                                        objectName: "tool:" + actionId
                                        actionId: modelData[0]
                                        text: modelData[1]
                                        isToggle: true
                                        isOn: UserSettings.orthographic === (index === 1)
                                        usable: bar.view.visible
                                        need: bar.needsView
                                        onChosen: if (!isOn)
                                            bar.actionChosen("view.switch_projection")
                                        onHasFocusChanged: if (hasFocus)
                                            bar.show(this)
                                    }
                                }
                            }
                        }
                        Gap {}
                        Tool {
                            actionId: "view.isolate"
                            text: qsTr("Only Selection")
                            isToggle: true
                            isOn: bar.document.isIsolated
                            usable: bar.view.visible && (bar.document.isIsolated || bar.hasSelection)
                            need: bar.needsSelection
                        }
                        Tool {
                            actionId: "view.show_cube"
                            text: qsTr("View Cube")
                            isToggle: true
                            isOn: UserSettings.showCube
                            usable: bar.view.visible
                        }
                    }
                }
            }
            ActionButton {
                objectName: "scrollToolsRight"
                Layout.fillHeight: true
                visible: lower.isTooNarrow
                enabled: !scroller.atXEnd
                focusPolicy: Qt.NoFocus
                text: "›"
                tip: qsTr("Shows more tools on the right.")
                need: qsTr("There are no more on this side.")
                Accessible.name: qsTr("More tools on the right")
                onClicked: bar.scrollBy(scroller.width / 2)
            }
        }
    }
}

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The numbers for what is done with the selection in a mesh.
Pane {
    id: bar

    required property MeshChangeTool tool

    // The user is done with the keyboard here.
    signal escaped
    // The user wants to see where it can't be done.
    signal problemShown

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus

    readonly property bool isMove: tool.mode === MeshChangeTool.Move
    readonly property bool isRotate: tool.mode === MeshChangeTool.Rotate
    readonly property bool isScale: tool.mode === MeshChangeTool.Scale
    readonly property bool isExtrude: tool.mode === MeshChangeTool.Extrude
    readonly property bool hasHandles: tool.mode <= MeshChangeTool.Extrude
    readonly property bool isMoving: hasHandles && !isExtrude
    readonly property bool isThicken: tool.mode === MeshChangeTool.Thicken
    readonly property bool showsDirection: (isExtrude || isThicken) && tool.way === MeshChangeTool.Free

    readonly property real millimeters: UserSettings.unitMillimeters

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    component Length: PlaneField {
        decimals: UserSettings.unitDecimals
        unit: UserSettings.unitName
        onEscaped: bar.escaped()
    }

    component Amount: PlaneField {
        // Of a length, which is shown in the unit of the user.
        readonly property real perUnit: bar.isMove ? bar.millimeters : 1
        property double amount: 0

        signal amountEntered(double number)

        visible: bar.isMoving
        value: amount / perUnit
        decimals: bar.isMove ? UserSettings.unitDecimals : 1
        unit: ""
        onEntered: number => amountEntered(number * perUnit)
        onEscaped: bar.escaped()
    }

    // Of one mode only.
    component Number: PlaneField {
        required property int mode

        visible: bar.tool.mode === mode
        decimals: 0
        onEscaped: bar.escaped()
    }

    component Choice: ComboBox {
        required property int mode

        visible: bar.tool.mode === mode
        focusPolicy: Qt.TabFocus
        implicitWidth: 210
    }

    component Part: PlaneField {
        visible: bar.showsDirection
        decimals: 3
        unit: ""
        onEscaped: bar.escaped()
    }

    ColumnLayout {
        spacing: 6

        FocusScope {
            id: numbers

            visible: bar.tool.hasSelection
            implicitWidth: rows.implicitWidth
            implicitHeight: rows.implicitHeight

            ColumnLayout {
                id: rows

                spacing: 6

                RowLayout {
                    spacing: 8

                    Label {
                        objectName: "meshChangeName"
                        font.bold: true
                        // In the order of MeshChangeTool.Mode.
                        text: ["", qsTr("Move by"), qsTr("Turn by"), qsTr("Scale to"), qsTr("Extrude"), qsTr("Line up"), qsTr("Merge"), qsTr("Add faces"), qsTr("Divide"), qsTr("Remesh"), qsTr("Simplify"), qsTr("Smooth"), qsTr("Stitch open edges"), qsTr("Fill holes"), qsTr("Turn faces over"), qsTr("Remove double and flat faces"), qsTr("Separate shared edges"), qsTr("Resolve crossings"), qsTr("Rebuild"), qsTr("Thicken")][bar.tool.mode]
                    }
                    Label {
                        objectName: "meshRepairPlace"
                        visible: bar.tool.isRepair
                        text: bar.tool.ignoresSelection || bar.tool.edit.count === 0 ? qsTr("in the whole part") : qsTr("at the selection")
                    }
                    Length {
                        visible: bar.tool.mode === MeshChangeTool.Stitch
                        text: qsTr("Up to")
                        fieldName: "meshStitchDistance"
                        value: bar.tool.stitchDistance / bar.millimeters
                        onEntered: number => bar.tool.stitchDistance = number * bar.millimeters
                    }
                    Choice {
                        objectName: "meshFilling"
                        mode: MeshChangeTool.FillHoles
                        implicitWidth: 180
                        // In the order of HoleFilling in core/document/mesh_change.h.
                        model: [qsTr("Flat"), qsTr("To a point in the middle"), qsTr("Curved, as around it")]
                        currentIndex: bar.tool.filling
                        onActivated: index => bar.tool.filling = index
                        Accessible.name: qsTr("How to fill")
                    }
                    Length {
                        visible: bar.tool.mode === MeshChangeTool.FillHoles
                        text: qsTr("Longest outline (0 for any)")
                        fieldName: "meshLongestHole"
                        value: bar.tool.longestHole / bar.millimeters
                        onEntered: number => bar.tool.longestHole = number * bar.millimeters
                    }
                    Length {
                        visible: bar.tool.mode === MeshChangeTool.Wrap
                        text: qsTr("Precision (0 for automatic)")
                        fieldName: "meshPrecision"
                        value: bar.tool.precision / bar.millimeters
                        onEntered: number => bar.tool.precision = number * bar.millimeters
                    }
                    Length {
                        visible: bar.tool.mode === MeshChangeTool.Wrap
                        text: qsTr("Close gaps up to")
                        fieldName: "meshWidestGap"
                        value: bar.tool.widestGap / bar.millimeters
                        onEntered: number => bar.tool.widestGap = number * bar.millimeters
                    }
                    Length {
                        visible: bar.isThicken
                        text: qsTr("Thickness")
                        fieldName: "meshThickness"
                        value: bar.tool.thickness / bar.millimeters
                        onEntered: number => bar.tool.thickness = number * bar.millimeters
                    }
                    Choice {
                        id: thickenWay

                        // Those of MeshChangeTool.Way that make sense here.
                        readonly property list<int> ways: [MeshChangeTool.Normal, MeshChangeTool.X, MeshChangeTool.Y, MeshChangeTool.Z, MeshChangeTool.View, MeshChangeTool.Free]

                        objectName: "meshThickenWay"
                        mode: MeshChangeTool.Thicken
                        implicitWidth: 170
                        model: [qsTr("To the hollow side"), qsTr("Along X"), qsTr("Along Y"), qsTr("Along Z"), qsTr("Towards me"), qsTr("Any direction")]
                        currentIndex: ways.indexOf(bar.tool.way)
                        onActivated: index => bar.tool.way = ways[index]
                        Accessible.name: qsTr("Direction")
                    }
                    TickBox {
                        objectName: "meshOtherSide"
                        visible: bar.isThicken
                        focusPolicy: Qt.TabFocus
                        text: qsTr("Other side")
                        tip: qsTr("Goes the opposite way. The arrow in the view shows where.")
                        checked: bar.tool.otherSide
                        onToggled: bar.tool.otherSide = checked
                    }
                    TickBox {
                        objectName: "meshRemovesWalls"
                        visible: bar.tool.mode === MeshChangeTool.SplitShared
                        focusPolicy: Qt.TabFocus
                        text: qsTr("Remove walls inside")
                        tip: qsTr("Surfaces inside a solid that end at its outside enclose nothing, so they go.")
                        checked: bar.tool.removesWalls
                        onToggled: bar.tool.removesWalls = checked
                    }
                    Amount {
                        text: "X"
                        fieldName: "meshChangeX"
                        amount: bar.tool.x
                        onAmountEntered: number => bar.tool.x = number
                    }
                    Amount {
                        text: "Y"
                        fieldName: "meshChangeY"
                        amount: bar.tool.y
                        onAmountEntered: number => bar.tool.y = number
                    }
                    Amount {
                        text: "Z"
                        fieldName: "meshChangeZ"
                        amount: bar.tool.z
                        onAmountEntered: number => bar.tool.z = number
                    }
                    Label {
                        visible: bar.isMoving
                        text: bar.isMove ? UserSettings.unitName : bar.isRotate ? "°" : "%"
                    }
                    TickBox {
                        objectName: "meshChangeProportional"
                        visible: bar.isScale
                        focusPolicy: Qt.TabFocus
                        text: qsTr("Keep proportions")
                        tip: qsTr("All sides grow or shrink alike.")
                        checked: bar.tool.isProportional
                        onToggled: bar.tool.isProportional = checked
                    }
                    Choice {
                        objectName: "meshLineUpTo"
                        mode: MeshChangeTool.LineUp
                        // In the order of LineUp in core/document/mesh_change.h.
                        model: [qsTr("Flat, as they are now"), qsTr("Flat, all at the same X"), qsTr("Flat, all at the same Y"), qsTr("Flat, all at the same Z"), qsTr("In a line, as they are now"), qsTr("In a line along X"), qsTr("In a line along Y"), qsTr("In a line along Z")]
                        currentIndex: bar.tool.lineUpTo
                        onActivated: index => bar.tool.lineUpTo = index
                        Accessible.name: qsTr("Line up")
                    }
                    Choice {
                        objectName: "meshMergesAll"
                        mode: MeshChangeTool.Merge
                        model: [qsTr("All into one"), qsTr("Those that are near")]
                        currentIndex: bar.tool.mergesAll ? 0 : 1
                        onActivated: index => bar.tool.mergesAll = index === 0
                        Accessible.name: qsTr("Merge")
                    }
                    Length {
                        visible: bar.tool.mode === MeshChangeTool.Merge && !bar.tool.mergesAll
                        text: qsTr("Up to")
                        fieldName: "meshMergeDistance"
                        value: bar.tool.mergeDistance / bar.millimeters
                        onEntered: number => bar.tool.mergeDistance = number * bar.millimeters
                    }
                    Number {
                        mode: MeshChangeTool.Divide
                        text: qsTr("Each edge into halves")
                        fieldName: "meshTimes"
                        value: bar.tool.times
                        unit: qsTr("times")
                        onEntered: number => bar.tool.times = Math.round(number)
                    }
                    Length {
                        visible: bar.tool.mode === MeshChangeTool.Remesh
                        text: qsTr("Edge length")
                        fieldName: "meshEdgeLength"
                        value: bar.tool.edgeLength / bar.millimeters
                        onEntered: number => bar.tool.edgeLength = number * bar.millimeters
                    }
                    TickBox {
                        objectName: "meshKeepsSharp"
                        visible: bar.tool.mode === MeshChangeTool.Remesh
                        focusPolicy: Qt.TabFocus
                        text: qsTr("Keep sharp edges")
                        tip: qsTr("Turn this off for rough scans, where every bump would count as sharp.")
                        checked: bar.tool.keepsSharp
                        onToggled: bar.tool.keepsSharp = checked
                    }
                    Number {
                        mode: MeshChangeTool.Simplify
                        text: qsTr("Keep")
                        fieldName: "meshKeptPercent"
                        value: bar.tool.keptPercent
                        unit: qsTr("% of the triangles")
                        onEntered: number => bar.tool.keptPercent = number
                    }
                    Length {
                        visible: bar.tool.mode === MeshChangeTool.Simplify
                        text: qsTr("Largest change")
                        fieldName: "meshLargestChange"
                        value: bar.tool.largestChange / bar.millimeters
                        onEntered: number => bar.tool.largestChange = number * bar.millimeters
                    }
                    Number {
                        mode: MeshChangeTool.Smooth
                        text: qsTr("Strength")
                        fieldName: "meshStrength"
                        value: bar.tool.strength
                        unit: "%"
                        onEntered: number => bar.tool.strength = Math.round(number)
                    }
                    Length {
                        visible: bar.isExtrude
                        text: qsTr("Distance")
                        fieldName: "meshChangeDistance"
                        value: bar.tool.distance / bar.millimeters
                        onEntered: number => bar.tool.distance = number * bar.millimeters
                    }
                    ComboBox {
                        objectName: "meshChangeWay"
                        visible: bar.isExtrude
                        focusPolicy: Qt.TabFocus
                        implicitWidth: 190
                        // In the order of MeshChangeTool.Way.
                        model: [qsTr("Away from the surface"), qsTr("Each point its own way"), qsTr("Along X"), qsTr("Along Y"), qsTr("Along Z"), qsTr("Towards me"), qsTr("Along an edge…"), qsTr("Any direction")]
                        currentIndex: bar.tool.way
                        onActivated: index => bar.tool.way = index
                        Accessible.name: qsTr("Direction")
                    }
                }

                RowLayout {
                    visible: bar.isMoving || bar.isThicken || bar.showsDirection || (bar.isExtrude && (bar.tool.makesTips || bar.tool.isSheet))
                    spacing: 8

                    Length {
                        visible: bar.isMoving
                        text: qsTr("Pull along what is around, up to")
                        fieldName: "meshChangeReach"
                        value: bar.tool.reach / bar.millimeters
                        onEntered: number => bar.tool.reach = number * bar.millimeters
                    }
                    Length {
                        visible: bar.isExtrude && bar.tool.makesTips
                        text: qsTr("Size of the face around each vertex")
                        fieldName: "meshChangeTip"
                        value: bar.tool.tipSize / bar.millimeters
                        onEntered: number => bar.tool.tipSize = number * bar.millimeters
                    }
                    Part {
                        text: "X"
                        fieldName: "meshChangeDirectionX"
                        value: bar.tool.directionX
                        onEntered: number => bar.tool.directionX = number
                    }
                    Part {
                        text: "Y"
                        fieldName: "meshChangeDirectionY"
                        value: bar.tool.directionY
                        onEntered: number => bar.tool.directionY = number
                    }
                    Part {
                        text: "Z"
                        fieldName: "meshChangeDirectionZ"
                        value: bar.tool.directionZ
                        onEntered: number => bar.tool.directionZ = number
                    }
                    TickBox {
                        objectName: "meshMayCut"
                        visible: bar.isThicken
                        focusPolicy: Qt.TabFocus
                        text: qsTr("Cut the surface where there is no room")
                        tip: qsTr("For rough scans that fold onto themselves. Otherwise the surface is only cut where it crosses itself already.")
                        checked: bar.tool.mayCut
                        onToggled: bar.tool.mayCut = checked
                    }
                    TickBox {
                        objectName: "meshChangeSolid"
                        visible: bar.isExtrude && bar.tool.isSheet
                        focusPolicy: Qt.TabFocus
                        text: qsTr("Make it solid")
                        tip: qsTr("Keeps the old surface as the other side, so that the result is closed.")
                        checked: bar.tool.makesSolid
                        onToggled: bar.tool.makesSolid = checked
                    }
                }
            }
        }

        RowLayout {
            spacing: 8

            Label {
                id: message

                objectName: "meshChangeText"
                Layout.fillWidth: true
                Layout.preferredWidth: 300
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (!bar.tool.hasSelection)
                        return qsTr("Select something in the mesh first.");
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    if (bar.tool.isChoosingEdge)
                        return qsTr("Click an edge that goes in the direction you want.");
                    if (bar.isExtrude && bar.tool.closedEdges > 0)
                        return qsTr("%L1 of these edges aren't open. A strip there is a fault that needs repair.").arg(bar.tool.closedEdges);
                    if (!bar.hasHandles)
                        return bar.tool.isWorking ? qsTr("Working…") : bar.tool.summary;
                    if (bar.isExtrude)
                        return qsTr("Drag the arrow, or type how far. The rings turn it.");
                    return qsTr("Drag a handle, or type numbers and press Apply.");
                }
            }
            PushButton {
                objectName: "meshChangeShow"
                visible: bar.tool.hasProblemPlace
                focusPolicy: Qt.TabFocus
                text: qsTr("Show Places")
                tip: qsTr("Moves the view to the marked places.")
                onClicked: bar.problemShown()
            }
            PushButton {
                objectName: "meshChangeCancel"
                focusPolicy: Qt.TabFocus
                text: bar.tool.isPending || !bar.hasHandles ? qsTr("Cancel") : qsTr("Close")
                onClicked: bar.tool.isPending ? bar.tool.reset() : bar.tool.mode = MeshChangeTool.Off
            }
            PushButton {
                objectName: "meshChangeApply"
                focusPolicy: Qt.TabFocus
                text: qsTr("Apply")
                need: message.text
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

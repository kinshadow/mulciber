pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Drawing flat shapes, and making a solid of them.
Pane {
    id: bar

    required property OutlineTool tool
    // Whether there is a face that could be drawn on.
    required property bool hasObjects

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: shapeNumbers.activeFocus || solidNumbers.activeFocus
    readonly property bool isPath: tool.shape === OutlineTool.PathShape
    readonly property bool isTurning: tool.use === OutlineTool.Turn

    readonly property string hint: {
        if (tool.problem !== "")
            return tool.problem;
        if (tool.isMaking)
            return isTurning ? qsTr("The line is the axis.") : "";
        if (tool.isChoosingFace)
            return qsTr("Click the flat face to draw on.");
        if (tool.isDrawing)
            return drawnText();
        switch (tool.pen) {
        case OutlineTool.Line:
            return qsTr("Click the corners. Click the first one again to close the shape.");
        case OutlineTool.Arc:
            return qsTr("Click where the arc starts, where it ends, and a place on it.");
        case OutlineTool.Rectangle:
            return qsTr("Click two opposite corners.");
        case OutlineTool.Circle:
            return qsTr("Click the middle, and a place on the circle.");
        default:
            return tool.shape === OutlineTool.NoShape ? qsTr("Click a shape or a corner. Drag it to move it.") : "";
        }
    }

    function lengthText(length: real): string {
        return qsTr("%1 %2").arg((length / UserSettings.unitMillimeters).toLocaleString(Qt.locale(), "f", UserSettings.unitDecimals)).arg(UserSettings.unitName);
    }

    function drawnText(): string {
        const size = lengthText(tool.drawnSize);
        switch (tool.drawnKind) {
        case OutlineTool.DrawnRectangle:
            return qsTr("%1 × %2").arg(size).arg(lengthText(tool.drawnSecondSize));
        case OutlineTool.DrawnCircle:
            return qsTr("Diameter %1").arg(size);
        case OutlineTool.DrawnArc:
            return tool.drawnSize > 0 ? qsTr("Radius %1").arg(size) : qsTr("Click a place on the arc.");
        default:
            return qsTr("Length %1, angle %2°").arg(size).arg(tool.drawnSecondSize.toLocaleString(Qt.locale(), "f", 1));
        }
    }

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
        onEscaped: bar.escaped()
    }

    component AngleField: PlaneField {
        decimals: 1
        unit: "°"
        onEscaped: bar.escaped()
    }

    component PenButton: ChoiceButton {
        required property int pen

        focusPolicy: Qt.TabFocus
        checked: bar.tool.pen === pen && !bar.tool.isChoosingFace
        onToggled: bar.tool.pen = pen
    }

    component UseButton: ChoiceButton {
        required property int use

        focusPolicy: Qt.TabFocus
        checked: bar.tool.use === use
        onToggled: bar.tool.use = use
    }

    ColumnLayout {
        spacing: 8

        RowLayout {
            visible: !bar.tool.isMaking
            spacing: 8

            Label {
                text: qsTr("Outline")
                font.bold: true
            }
            PenButton {
                objectName: "outlineSelect"
                pen: OutlineTool.Select
                text: qsTr("Select")
                tip: qsTr("Chooses and moves what is drawn. Corners can be dragged too.")
            }
            PenButton {
                objectName: "outlineLine"
                pen: OutlineTool.Line
                text: qsTr("Line")
                tip: qsTr("Draws straight lines from corner to corner. Arcs can be in the same shape.")
            }
            PenButton {
                objectName: "outlineArc"
                pen: OutlineTool.Arc
                text: qsTr("Arc")
                tip: qsTr("Draws parts of circles. Lines can be in the same shape.")
            }
            PenButton {
                objectName: "outlineRectangle"
                pen: OutlineTool.Rectangle
                text: qsTr("Rectangle")
                tip: qsTr("Draws a rectangle. Its corners can be rounded afterwards.")
            }
            PenButton {
                objectName: "outlineCircle"
                pen: OutlineTool.Circle
                text: qsTr("Circle")
                tip: qsTr("Draws a circle around its middle.")
            }
        }

        RowLayout {
            visible: bar.tool.isMaking
            spacing: 8

            Label {
                text: qsTr("Outline")
                font.bold: true
            }
            UseButton {
                objectName: "outlineRaise"
                use: OutlineTool.Raise
                text: qsTr("Raise")
                tip: qsTr("Makes it as high as you say.")
            }
            UseButton {
                objectName: "outlineCut"
                use: OutlineTool.Cut
                text: qsTr("Cut in")
                tip: qsTr("Takes it away from the object, as deep as you say.")
                need: qsTr("Draw on a face of an object to cut into it.")
                enabled: bar.tool.isOnFace
            }
            UseButton {
                objectName: "outlineTurn"
                use: OutlineTool.Turn
                text: qsTr("Turn")
                tip: qsTr("Turns it around an axis, as on a lathe.")
            }
            TickBox {
                objectName: "outlineTurnCuts"
                visible: bar.isTurning && bar.tool.isOnFace
                focusPolicy: Qt.TabFocus
                text: qsTr("Cut away")
                tip: qsTr("Takes the turned shape away from the object.")
                checked: bar.tool.turnCuts
                onToggled: bar.tool.turnCuts = checked
            }
        }

        FocusScope {
            id: shapeNumbers

            visible: !bar.tool.isMaking && bar.tool.shape !== OutlineTool.NoShape
            implicitWidth: shapeGrid.implicitWidth
            implicitHeight: shapeGrid.implicitHeight

            GridLayout {
                id: shapeGrid

                columns: 4
                columnSpacing: 12
                rowSpacing: 4

                LengthField {
                    text: bar.tool.shape === OutlineTool.RectangleShape ? qsTr("Left") : qsTr("Across")
                    fieldName: "outlineX"
                    length: bar.tool.x
                    onLengthEntered: length => bar.tool.x = length
                }
                LengthField {
                    text: bar.tool.shape === OutlineTool.RectangleShape ? qsTr("Bottom") : qsTr("Up")
                    fieldName: "outlineY"
                    length: bar.tool.y
                    onLengthEntered: length => bar.tool.y = length
                }
                LengthField {
                    visible: !bar.isPath
                    text: bar.tool.shape === OutlineTool.CircleShape ? qsTr("Diameter") : qsTr("Width")
                    fieldName: "outlineWidth"
                    length: bar.tool.width
                    onLengthEntered: length => bar.tool.width = length
                }
                LengthField {
                    visible: bar.tool.shape === OutlineTool.RectangleShape
                    text: qsTr("Height")
                    fieldName: "outlineHeight"
                    length: bar.tool.height
                    onLengthEntered: length => bar.tool.height = length
                }
                LengthField {
                    visible: bar.tool.shape === OutlineTool.RectangleShape
                    text: qsTr("Corner radius")
                    fieldName: "outlineCorner"
                    length: bar.tool.corner
                    onLengthEntered: length => bar.tool.corner = length
                }
                LengthField {
                    visible: bar.isPath && bar.tool.hasStep
                    text: qsTr("Length")
                    fieldName: "outlineLength"
                    length: bar.tool.length
                    onLengthEntered: length => bar.tool.length = length
                }
                AngleField {
                    visible: bar.isPath && bar.tool.hasStep
                    text: qsTr("Angle")
                    fieldName: "outlineAngle"
                    value: bar.tool.angle
                    onEntered: number => bar.tool.angle = number
                }
                LengthField {
                    // 0 is a straight line.
                    visible: bar.isPath && bar.tool.hasStep
                    text: qsTr("Arc radius")
                    fieldName: "outlineRadius"
                    length: bar.tool.radius
                    onLengthEntered: length => bar.tool.radius = length
                }
            }
        }

        FocusScope {
            id: solidNumbers

            visible: bar.tool.isMaking
            implicitWidth: solidRow.implicitWidth
            implicitHeight: solidRow.implicitHeight

            RowLayout {
                id: solidRow

                spacing: 12

                LengthField {
                    visible: !bar.isTurning
                    text: bar.tool.use === OutlineTool.Cut ? qsTr("Depth") : qsTr("Height")
                    fieldName: "outlineDepth"
                    length: bar.tool.depth
                    onLengthEntered: length => bar.tool.depth = length
                }
                AngleField {
                    visible: bar.isTurning
                    text: qsTr("Turn by")
                    fieldName: "outlineTurnBy"
                    value: bar.tool.turn
                    onEntered: number => bar.tool.turn = number
                }
                ChoiceButton {
                    objectName: "outlineAxisUpright"
                    visible: bar.isTurning
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Axis upright")
                    tip: qsTr("The axis goes up and down in the drawing.")
                    checked: !bar.tool.isAxisLevel
                    onToggled: bar.tool.isAxisLevel = false
                }
                ChoiceButton {
                    objectName: "outlineAxisLevel"
                    visible: bar.isTurning
                    focusPolicy: Qt.TabFocus
                    text: qsTr("Level")
                    tip: qsTr("The axis goes from left to right in the drawing.")
                    checked: bar.tool.isAxisLevel
                    onToggled: bar.tool.isAxisLevel = true
                }
                LengthField {
                    visible: bar.isTurning
                    text: qsTr("at")
                    fieldName: "outlineAxis"
                    length: bar.tool.axis
                    onLengthEntered: length => bar.tool.axis = length
                }
            }
        }

        Label {
            objectName: "outlineHint"
            visible: text !== ""
            Layout.maximumWidth: 480
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: bar.hint
        }

        RowLayout {
            spacing: 8

            PushButton {
                objectName: "outlineOnFace"
                visible: !bar.tool.isMaking && !bar.tool.isEditing && !bar.tool.isChoosingFace
                focusPolicy: Qt.TabFocus
                text: qsTr("On a Face…")
                tip: qsTr("Draws on a flat face of an object. What is made becomes a part of it. Shapes that are already drawn move there.")
                need: qsTr("There is no object yet.")
                enabled: bar.hasObjects
                onClicked: bar.tool.isChoosingFace = true
            }
            TickBox {
                objectName: "outlineHole"
                visible: !bar.tool.isMaking && bar.tool.shape !== OutlineTool.NoShape
                focusPolicy: Qt.TabFocus
                text: qsTr("Hole")
                tip: qsTr("Takes this shape away from those that were drawn before it.")
                checked: bar.tool.isHole
                onToggled: bar.tool.isHole = checked
            }
            PushButton {
                objectName: "outlineRemove"
                visible: !bar.tool.isMaking && bar.tool.shape !== OutlineTool.NoShape
                focusPolicy: Qt.TabFocus
                text: qsTr("Remove")
                tip: qsTr("Removes this shape from the drawing.")
                onClicked: bar.tool.removeSelected()
            }
            PushButton {
                objectName: "outlineClose"
                visible: bar.tool.drawnKind === OutlineTool.DrawnLine
                focusPolicy: Qt.TabFocus
                text: qsTr("Close Shape")
                tip: qsTr("Goes back to the first corner with a straight line.")
                onClicked: bar.tool.finishPath()
            }
            Item {
                Layout.fillWidth: true
            }
            PushButton {
                objectName: "outlineBack"
                visible: bar.tool.isMaking
                focusPolicy: Qt.TabFocus
                text: qsTr("Back")
                tip: qsTr("Goes back to the drawing.")
                onClicked: bar.tool.isMaking = false
            }
            PushButton {
                objectName: "outlineNext"
                visible: !bar.tool.isMaking
                focusPolicy: Qt.TabFocus
                text: qsTr("Next")
                tip: qsTr("Raises, cuts or turns what is drawn.")
                need: qsTr("Draw a shape first.")
                enabled: bar.tool.hasShapes
                onClicked: bar.tool.isMaking = true
            }
            PushButton {
                objectName: "outlineApply"
                visible: bar.tool.isMaking
                focusPolicy: Qt.TabFocus
                text: bar.tool.isEditing ? qsTr("Change") : qsTr("Add")
                tip: bar.tool.isEditing ? qsTr("Changes the solid.") : qsTr("Adds the solid. Its drawing can be changed later.")
                need: qsTr("There is no solid yet.")
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
            PushButton {
                objectName: "closeOutlineBar"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                tip: qsTr("Ends without adding anything.")
                onClicked: bar.tool.isActive = false
            }
        }
    }
}

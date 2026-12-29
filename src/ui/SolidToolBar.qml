import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The choices for merging, subtracting, intersecting, splitting and joining.
Pane {
    id: bar

    required property SolidTool tool

    // The user is done with the keyboard here.
    signal escaped

    // The user wants to repair the object that isn't a solid.
    signal repairChosen

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus || distances.activeFocus

    // From SolidTool::Mode.
    readonly property int subtractMode: 1
    readonly property int splitMode: 3
    readonly property int joinMode: 5
    readonly property int subtractFromAllMode: 6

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
                objectName: "solidToolText"
                Layout.fillWidth: true
                Layout.maximumWidth: 460
                elide: Text.ElideRight
                font.bold: true
                textFormat: Text.PlainText
                text: {
                    const others = bar.tool.otherNames.join(", ");
                    switch (bar.tool.mode) {
                    case 0:
                        return qsTr("Merge %1 with %2").arg(bar.tool.baseName).arg(others);
                    case 1:
                        return qsTr("Cut %1 with %2").arg(bar.tool.baseName).arg(others);
                    case 2:
                        return qsTr("Keep what %1 shares with %2").arg(bar.tool.baseName).arg(others);
                    case 4:
                        return qsTr("Cut the holes");
                    case 5:
                        return qsTr("Join %1 with %2").arg(bar.tool.baseName).arg(others);
                    case 6:
                        return qsTr("Take %1 away from all others").arg(others);
                    default:
                        return qsTr("Split along a plane");
                    }
                }
            }
            Button {
                objectName: "swapButton"
                visible: bar.tool.mode === bar.subtractMode
                text: qsTr("Swap")
                onClicked: bar.tool.swap()

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Cut the next selected object instead")
            }
            TickBox {
                objectName: "keepsOthersBox"
                visible: bar.tool.mode === bar.subtractMode || bar.tool.mode === bar.subtractFromAllMode
                text: qsTr("Keep the cutters")
                checked: bar.tool.keepsOthers
                onToggled: bar.tool.keepsOthers = checked
            }
            TickBox {
                objectName: "makesHolesBox"
                visible: bar.tool.mode === bar.subtractMode
                text: qsTr("Only make a hole")
                checked: bar.tool.makesHoles
                onToggled: bar.tool.makesHoles = checked

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("The cutters become holes that can still be moved. They are cut later, here or by the slicer.")
            }
        }

        RowLayout {
            spacing: 8
            visible: bar.tool.choosesPainting

            TickBox {
                objectName: "keepsPaintingBox"
                text: qsTr("Keep painting")
                checked: bar.tool.keepsPainting
                onToggled: {
                    bar.tool.keepsPainting = checked;
                    checked = Qt.binding(() => bar.tool.keepsPainting);
                }

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Colors and painting stay on what is left. Without it, the result has one color.")
            }
            Label {
                visible: surfacesBox.visible
                enabled: surfacesBox.enabled
                text: qsTr("Inside the cut")
            }
            ComboBox {
                id: surfacesBox

                objectName: "surfacesBox"
                visible: count > 0
                enabled: bar.tool.keepsPainting
                implicitWidth: 180
                model: bar.tool.surfaceChoices
                textRole: "name"
                currentIndex: bar.tool.surfaceChoice
                onActivated: index => {
                    bar.tool.surfaceChoice = index;
                    currentIndex = Qt.binding(() => bar.tool.surfaceChoice);
                }
                Accessible.name: qsTr("Inside the cut")

                delegate: ItemDelegate {
                    id: choice

                    required property int index
                    required property surfaceChoice modelData

                    width: ListView.view.width
                    text: modelData.name
                    highlighted: ListView.isCurrentItem

                    Rectangle {
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: 16
                        height: 16
                        visible: choice.modelData.color.a > 0
                        color: choice.modelData.color
                        border.color: choice.palette.mid
                    }
                }
            }
        }

        FocusScope {
            id: numbers

            implicitWidth: numberRow.implicitWidth
            implicitHeight: numberRow.implicitHeight
            visible: bar.tool.mode === bar.splitMode

            RowLayout {
                id: numberRow

                spacing: 12

                PlaneField {
                    text: qsTr("Position")
                    fieldName: "planePosition"
                    value: bar.tool.planePosition / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.planePosition = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    text: qsTr("Lean back")
                    fieldName: "leanBack"
                    value: bar.tool.leanBack
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.leanBack = number
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    text: qsTr("Lean right")
                    fieldName: "leanRight"
                    value: bar.tool.leanRight
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.tool.leanRight = number
                    onEscaped: bar.escaped()
                }
            }
        }

        FocusScope {
            id: distances

            implicitWidth: distanceRow.implicitWidth
            implicitHeight: distanceRow.implicitHeight
            visible: bar.tool.mode === bar.joinMode

            RowLayout {
                id: distanceRow

                spacing: 12

                PlaneField {
                    text: qsTr("Largest gap")
                    fieldName: "largestGap"
                    value: bar.tool.largestGap / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.largestGap = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    visible: bar.tool.joinsOpenings
                    text: qsTr("Move corners at most")
                    fieldName: "largestMove"
                    value: bar.tool.largestMove / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.largestMove = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
                TickBox {
                    objectName: "linesUpHolesBox"
                    visible: bar.tool.canLineUpHoles
                    text: qsTr("Line up the holes")
                    checked: bar.tool.linesUpHoles
                    onToggled: bar.tool.linesUpHoles = checked

                    ToolTip.visible: hovered
                    ToolTip.delay: 600
                    ToolTip.text: qsTr("Moves %1, so that holes that meet are in line").arg(bar.tool.otherNames.join(", "))
                }
                Button {
                    objectName: "pairAutomaticallyButton"
                    visible: bar.tool.pairsByHand
                    text: qsTr("Pair Automatically")
                    onClicked: bar.tool.pairAutomatically()

                    ToolTip.visible: hovered
                    ToolTip.delay: 600
                    ToolTip.text: qsTr("Forgets the openings that you paired or left open")
                }
            }
        }

        RowLayout {
            spacing: 8

            Label {
                visible: keptSideBox.visible
                text: qsTr("Keep")
            }
            ComboBox {
                id: keptSideBox

                objectName: "keptSideBox"
                visible: bar.tool.mode === bar.splitMode
                implicitWidth: 180
                // In the order of KeptSide in core/document/combine.h.
                model: [qsTr("Both sides"), qsTr("The arrow's side"), qsTr("The other side")]
                currentIndex: bar.tool.keptSide
                onActivated: index => bar.tool.keptSide = index
                Accessible.name: qsTr("Keep")
            }
            Label {
                visible: pullApartSlider.visible
                text: qsTr("Pull apart")
            }
            Slider {
                id: pullApartSlider

                objectName: "pullApartSlider"
                visible: bar.tool.mode === bar.splitMode && bar.tool.keptSide === 0
                implicitWidth: 120
                value: bar.tool.pullApart
                onMoved: bar.tool.pullApart = value
                Accessible.name: qsTr("Pull apart")

                ToolTip.visible: hovered && !pressed
                ToolTip.delay: 600
                ToolTip.text: qsTr("Moves the two sides away from each other in the view, to look inside. The result stays where it is.")
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: bar.tool.progress >= 0
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                objectName: "solidToolProblem"
                Layout.fillWidth: true
                Layout.maximumWidth: 420
                visible: bar.tool.progress < 0
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: bar.tool.hint
            }
            Button {
                objectName: "solidToolRepair"
                visible: bar.tool.needsRepair
                text: qsTr("Repair")
                onClicked: bar.repairChosen()

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Repairs that object. After that, you can combine again.")
            }
            Button {
                objectName: "solidToolCancel"
                text: qsTr("Cancel")
                onClicked: bar.tool.cancel()
            }
            Button {
                objectName: "solidToolApply"
                text: qsTr("Apply")
                highlighted: true
                enabled: bar.tool.canApply
                onClicked: bar.tool.apply()
            }
        }
    }
}

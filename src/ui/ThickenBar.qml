import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How thick open surfaces get, and what comes out.
Pane {
    id: bar

    required property ThickenTool tool

    // The user is done with the keyboard here.
    signal escaped
    // The user wants to see where there is too little room.
    signal placesShown

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Thicken")
                font.bold: true
            }
            FocusScope {
                id: numbers

                implicitWidth: field.implicitWidth
                implicitHeight: field.implicitHeight

                PlaneField {
                    id: field

                    text: qsTr("Thickness")
                    fieldName: "thickenThickness"
                    value: bar.tool.thickness / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.thickness = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
            TickBox {
                objectName: "thickenOtherSide"
                focusPolicy: Qt.TabFocus
                text: qsTr("Other side")
                tip: qsTr("Goes the opposite way. The arrow in the view shows where.")
                checked: bar.tool.otherSide
                onToggled: bar.tool.otherSide = checked
            }
            TickBox {
                objectName: "thickenMayCut"
                focusPolicy: Qt.TabFocus
                text: qsTr("Cut the surface where there is no room")
                tip: qsTr("For rough scans that fold onto themselves. Otherwise the surface is only cut where it crosses itself already.")
                checked: bar.tool.mayCut
                onToggled: bar.tool.mayCut = checked
            }
        }

        RowLayout {
            spacing: 8

            ProgressBar {
                objectName: "thickenProgress"
                Layout.preferredWidth: 120
                visible: bar.tool.isWorking
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                id: message

                objectName: "thickenText"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    return bar.tool.isWorking ? qsTr("Working…") : bar.tool.summary;
                }
            }
            PushButton {
                objectName: "thickenShow"
                visible: bar.tool.hasMarkedPlace
                focusPolicy: Qt.TabFocus
                text: qsTr("Show Places")
                tip: qsTr("Moves the view to the marked places.")
                onClicked: bar.placesShown()
            }
            PushButton {
                objectName: "thickenCancel"
                focusPolicy: Qt.TabFocus
                text: qsTr("Cancel")
                onClicked: bar.tool.isActive = false
            }
            PushButton {
                objectName: "thickenApply"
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

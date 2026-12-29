import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Which objects overlap or are too near to each other.
Pane {
    id: bar

    required property FitTool tool
    // Of the areas in the view.
    required property color overlapColor
    required property color nearColor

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

    component Mark: Rectangle {
        implicitWidth: 12
        implicitHeight: 12
        radius: 2
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Check fit")
                font.bold: true
            }
            FocusScope {
                id: numbers

                implicitWidth: gapField.implicitWidth
                implicitHeight: gapField.implicitHeight

                PlaneField {
                    id: gapField

                    text: qsTr("Smallest gap")
                    fieldName: "fitGap"
                    value: bar.tool.gap / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.tool.gap = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
            }
            Mark {
                color: bar.overlapColor
            }
            Label {
                text: qsTr("Overlap")
            }
            Mark {
                color: bar.nearColor
            }
            Label {
                text: qsTr("Too near")
            }
            Item {
                Layout.fillWidth: true
            }
            PushButton {
                objectName: "closeFitButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.tool.isActive = false
            }
        }

        Label {
            objectName: "fitText"
            Layout.fillWidth: true
            textFormat: Text.PlainText
            elide: Text.ElideRight
            text: {
                if (bar.tool.isWorking)
                    return qsTr("Checking…");
                if (bar.tool.pairs.length === 0)
                    return bar.tool.isAboutSelection ? qsTr("The selection has enough room.") : qsTr("Everything has enough room.");
                return bar.tool.isAboutSelection ? qsTr("Only what is beside the selection:") : qsTr("Between all objects:");
            }
        }

        LineList {
            objectName: "fitList"
            Layout.fillWidth: true
            lines: bar.tool.pairs
        }
    }
}

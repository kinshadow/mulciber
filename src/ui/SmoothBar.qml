import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How strongly objects are smoothed, and what comes out.
Pane {
    id: bar

    required property SmoothTool tool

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

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Smooth")
                font.bold: true
            }
            Label {
                text: qsTr("Strength")
            }
            Slider {
                objectName: "smoothSlider"
                implicitWidth: 180
                focusPolicy: Qt.TabFocus
                from: 1
                to: 100
                stepSize: 1
                value: bar.tool.strength
                onMoved: bar.tool.strength = value
                Accessible.name: qsTr("Strength")
            }
            FocusScope {
                id: numbers

                implicitWidth: field.implicitWidth
                implicitHeight: field.implicitHeight

                NumberField {
                    id: field

                    objectName: "smoothStrength"
                    implicitWidth: 56
                    name: qsTr("Strength in percent")
                    value: bar.tool.strength
                    decimals: 0
                    onEntered: number => bar.tool.strength = Math.max(1, Math.min(number, 100))
                    onEscaped: bar.escaped()
                }
            }
            Label {
                text: "%"
            }
        }

        RowLayout {
            spacing: 8

            ProgressBar {
                objectName: "smoothProgress"
                Layout.preferredWidth: 120
                visible: bar.tool.isWorking
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                id: message

                objectName: "smoothText"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    return bar.tool.isWorking ? qsTr("Smoothing…") : bar.tool.summary;
                }
            }
            PushButton {
                objectName: "smoothCancel"
                focusPolicy: Qt.TabFocus
                text: qsTr("Cancel")
                onClicked: bar.tool.isActive = false
            }
            PushButton {
                objectName: "smoothApply"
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

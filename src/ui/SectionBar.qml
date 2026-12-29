import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Where the section view cuts.
Pane {
    id: bar

    required property SectionView section

    // The user is done with the keyboard here.
    signal escaped

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: numbers.activeFocus || slider.activeFocus

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    ColumnLayout {
        spacing: 6

        RowLayout {
            spacing: 6

            Label {
                text: qsTr("Section")
                font.bold: true
            }
            PushButton {
                objectName: "openFrontButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Front")
                tip: qsTr("Leave out what is in front.")
                onClicked: bar.section.openFront()
            }
            PushButton {
                objectName: "openRightButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Right")
                tip: qsTr("Leave out what is on the right.")
                onClicked: bar.section.openRight()
            }
            PushButton {
                objectName: "openTopButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Top")
                tip: qsTr("Leave out what is on top.")
                onClicked: bar.section.openTop()
            }
            PushButton {
                objectName: "turnAroundButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Other Side")
                tip: qsTr("Leave out the other side of the plane.")
                onClicked: bar.section.turnAround()
            }
            Item {
                Layout.fillWidth: true
            }
            PushButton {
                objectName: "closeSectionButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.section.isActive = false
            }
        }

        Slider {
            id: slider

            objectName: "sectionSlider"
            Layout.fillWidth: true
            focusPolicy: Qt.TabFocus
            from: bar.section.minimum
            to: bar.section.maximum
            value: bar.section.position
            onMoved: bar.section.position = value
            Accessible.name: qsTr("Position")
        }

        FocusScope {
            id: numbers

            implicitWidth: numberRow.implicitWidth
            implicitHeight: numberRow.implicitHeight

            RowLayout {
                id: numberRow

                spacing: 12

                PlaneField {
                    text: qsTr("Position")
                    fieldName: "sectionPosition"
                    value: bar.section.position / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    unit: UserSettings.unitName
                    onEntered: number => bar.section.position = number * UserSettings.unitMillimeters
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    text: qsTr("Lean back")
                    fieldName: "sectionLeanBack"
                    value: bar.section.leanBack
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.section.leanBack = number
                    onEscaped: bar.escaped()
                }
                PlaneField {
                    text: qsTr("Lean right")
                    fieldName: "sectionLeanRight"
                    value: bar.section.leanRight
                    decimals: 1
                    unit: "°"
                    onEntered: number => bar.section.leanRight = number
                    onEscaped: bar.escaped()
                }
            }
        }
    }
}

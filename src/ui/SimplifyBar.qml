import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How far objects are simplified, and what comes out.
Pane {
    id: bar

    required property SimplifyTool tool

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
                text: qsTr("Simplify")
                font.bold: true
            }
            ChoiceButton {
                objectName: "simplifyByChange"
                focusPolicy: Qt.TabFocus
                text: qsTr("Largest change")
                tip: qsTr("Takes out as many triangles as it can without going farther from the surface.")
                checked: !bar.tool.byCount
                onClicked: bar.tool.byCount = false
            }
            ChoiceButton {
                objectName: "simplifyByCount"
                focusPolicy: Qt.TabFocus
                text: qsTr("Number of triangles")
                tip: qsTr("Goes on until so many are left.")
                checked: bar.tool.byCount
                onClicked: bar.tool.byCount = true
            }
            FocusScope {
                id: numbers

                implicitWidth: fields.implicitWidth
                implicitHeight: fields.implicitHeight

                RowLayout {
                    id: fields

                    spacing: 4

                    NumberField {
                        objectName: "simplifyChange"
                        visible: !bar.tool.byCount
                        name: qsTr("Largest change")
                        value: bar.tool.change / UserSettings.unitMillimeters
                        // Finer than elsewhere, since this is mostly a small part of a millimeter.
                        decimals: UserSettings.unitDecimals + 1
                        onEntered: number => bar.tool.change = number * UserSettings.unitMillimeters
                        onEscaped: bar.escaped()
                    }
                    Label {
                        visible: !bar.tool.byCount
                        text: UserSettings.unitName
                    }
                    NumberField {
                        objectName: "simplifyCount"
                        visible: bar.tool.byCount
                        name: qsTr("Number of triangles")
                        value: bar.tool.count
                        decimals: 0
                        onEntered: number => bar.tool.count = Math.min(number, 2000000000)
                        onEscaped: bar.escaped()
                    }
                }
            }
        }

        RowLayout {
            spacing: 8

            ProgressBar {
                objectName: "simplifyProgress"
                Layout.preferredWidth: 120
                visible: bar.tool.isWorking
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                id: message

                objectName: "simplifyText"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    return bar.tool.isWorking ? qsTr("Simplifying…") : bar.tool.summary;
                }
            }
            PushButton {
                objectName: "simplifyCancel"
                focusPolicy: Qt.TabFocus
                text: qsTr("Cancel")
                onClicked: bar.tool.isActive = false
            }
            PushButton {
                objectName: "simplifyApply"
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

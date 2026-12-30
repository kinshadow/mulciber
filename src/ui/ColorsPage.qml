pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// The colors of the view that mean something (U19). Changes take effect at once.
ColumnLayout {
    id: page

    // The number of the color that is being chosen.
    property int chosen: 0

    spacing: 10

    ColorDialog {
        id: colorDialog

        title: qsTr("Choose a Color")
        onAccepted: ViewColors.change(page.chosen, selectedColor)
    }

    RowLayout {
        spacing: 12

        Label {
            text: qsTr("Show and change those for")
        }
        ChoiceButton {
            objectName: "lightLook"
            text: qsTr("Light")
            tip: qsTr("Shows Mulciber in light colors until it closes.")
            checked: !ViewColors.isDark
            onClicked: UserSettings.showForNow(false)
        }
        ChoiceButton {
            objectName: "darkLook"
            text: qsTr("Dark")
            tip: qsTr("Shows Mulciber in dark colors until it closes.")
            checked: ViewColors.isDark
            onClicked: UserSettings.showForNow(true)
        }
    }

    ScrollView {
        id: scroll

        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true

        GridLayout {
            width: scroll.availableWidth
            columns: 2
            columnSpacing: 20
            rowSpacing: 4

            Repeater {
                model: ViewColors.items

                RowLayout {
                    id: row

                    required property int index
                    required property viewColorItem modelData

                    objectName: `viewColor${index}`
                    Layout.fillWidth: true
                    // Both columns have the same width.
                    Layout.preferredWidth: 1
                    Layout.minimumHeight: 34
                    spacing: 8

                    AbstractButton {
                        id: swatch

                        objectName: "swatch"
                        implicitWidth: 44
                        implicitHeight: 26
                        Accessible.name: qsTr("Change: %1").arg(row.modelData.name)
                        Accessible.description: row.modelData.warning
                        onClicked: {
                            page.chosen = row.index;
                            colorDialog.selectedColor = row.modelData.color;
                            colorDialog.open();
                        }

                        HelpTip {
                            name: qsTr("Change: %1").arg(row.modelData.name)
                        }

                        // As it looks in the view.
                        background: Rectangle {
                            color: ViewColors.background
                            radius: 3
                            border.color: swatch.visualFocus ? swatch.palette.highlight : swatch.palette.placeholderText
                            border.width: swatch.visualFocus ? 3 : 1
                        }
                        contentItem: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                width: 26
                                height: 12
                                radius: 2
                                color: row.modelData.color
                            }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: row.modelData.name
                        }
                        Label {
                            objectName: "warning"
                            Layout.fillWidth: true
                            visible: text !== ""
                            wrapMode: Text.Wrap
                            font.pixelSize: 11
                            text: row.modelData.warning === "" ? "" : "⚠ " + row.modelData.warning
                        }
                    }
                    PushButton {
                        objectName: "resetColor"
                        visible: row.modelData.isOwn
                        text: qsTr("Reset")
                        tip: qsTr("Goes back to the usual color.")
                        Accessible.name: qsTr("Reset: %1").arg(row.modelData.name)
                        onClicked: ViewColors.reset(row.index)
                    }
                }
            }
        }
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("These sets are for light and dark. The colors in them stay apart for people who can't tell some colors from each other.")
    }
    Flow {
        Layout.fillWidth: true
        spacing: 8

        Repeater {
            model: ViewColors.sets

            PushButton {
                required property int index
                required property string modelData

                objectName: `colorSet${index}`
                text: modelData
                tip: index === 0 ? qsTr("For protanopia and deuteranopia: red and green look alike.") : qsTr("For tritanopia: blue and green, or yellow and pink, look alike.")
                onClicked: ViewColors.useSet(index)
            }
        }
        PushButton {
            objectName: "resetColors"
            enabled: ViewColors.hasOwn
            text: qsTr("Reset All")
            tip: qsTr("Goes back to the usual colors, for light and dark.")
            need: qsTr("All of them are the usual ones.")
            onClicked: ViewColors.resetAll()
        }
    }
}

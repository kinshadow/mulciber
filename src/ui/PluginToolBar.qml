pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// The settings of a plugin's tool, and what comes out.
Pane {
    id: bar

    required property PluginTool tool

    // The user is done with the keyboard here.
    signal escaped

    // True while something is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: settings.activeFocus

    padding: 8

    background: Rectangle {
        color: bar.palette.window
        border.color: bar.palette.mid
        radius: 4
    }

    // Lengths are in millimeters for the plugin, and as the user likes them here.
    component NumberSetting: RowLayout {
        id: numberRow

        required property var modelData

        readonly property bool isLength: modelData.unit === "mm"
        readonly property double millimeters: isLength ? UserSettings.unitMillimeters : 1

        spacing: 4

        Label {
            text: numberRow.modelData.name
            textFormat: Text.PlainText
        }
        NumberField {
            objectName: "value:" + numberRow.modelData.id
            name: numberRow.modelData.name
            value: (bar.tool.values[numberRow.modelData.id] ?? 0) / numberRow.millimeters
            decimals: numberRow.modelData.isWhole ? 0 : numberRow.isLength ? UserSettings.unitDecimals : 2
            onEntered: number => bar.tool.setValue(numberRow.modelData.id, number * numberRow.millimeters)
            onEscaped: bar.escaped()
        }
        Label {
            visible: text !== ""
            text: numberRow.isLength ? UserSettings.unitName : numberRow.modelData.unit === "deg" ? "°" : numberRow.modelData.unit
        }
    }

    component SwitchSetting: TickBox {
        required property var modelData

        objectName: "value:" + modelData.id
        focusPolicy: Qt.TabFocus
        text: modelData.name
        tip: modelData.about
        checked: bar.tool.values[modelData.id] ?? false
        onToggled: bar.tool.setValue(modelData.id, checked)
    }

    component ChoiceSetting: RowLayout {
        id: choiceRow

        required property var modelData

        spacing: 4

        Label {
            text: choiceRow.modelData.name
            textFormat: Text.PlainText
        }
        ComboBox {
            objectName: "value:" + choiceRow.modelData.id
            focusPolicy: Qt.TabFocus
            model: choiceRow.modelData.names
            currentIndex: choiceRow.modelData.ids.indexOf(bar.tool.values[choiceRow.modelData.id])
            onActivated: index => bar.tool.setValue(choiceRow.modelData.id, choiceRow.modelData.ids[index])
            Accessible.name: choiceRow.modelData.name
        }
    }

    component TextSetting: RowLayout {
        id: textRow

        required property var modelData

        spacing: 4

        Label {
            text: textRow.modelData.name
            textFormat: Text.PlainText
        }
        TextField {
            id: textField

            readonly property string value: bar.tool.values[textRow.modelData.id] ?? ""

            objectName: "value:" + textRow.modelData.id
            implicitWidth: 180
            selectByMouse: true
            text: value
            onValueChanged: text = value
            onEditingFinished: bar.tool.setValue(textRow.modelData.id, text)
            Accessible.name: textRow.modelData.name
            Keys.onEscapePressed: {
                text = value;
                bar.escaped();
            }
        }
    }

    component ColorSetting: RowLayout {
        id: colorRow

        required property var modelData

        spacing: 4

        Label {
            text: colorRow.modelData.name
            textFormat: Text.PlainText
        }
        ColorSwatch {
            objectName: "value:" + colorRow.modelData.id
            name: colorRow.modelData.name
            color: bar.tool.values[colorRow.modelData.id] ?? "black"
            isCurrent: false
            onClicked: {
                colorDialog.setting = colorRow.modelData.id;
                colorDialog.selectedColor = color;
                colorDialog.open();
            }
            Accessible.role: Accessible.Button
        }
    }

    component FilamentSetting: RowLayout {
        id: filamentRow

        required property var modelData

        spacing: 4

        Label {
            text: filamentRow.modelData.name
            textFormat: Text.PlainText
        }
        Label {
            visible: bar.tool.filaments.length === 0
            opacity: 0.8
            text: qsTr("This document has none.")
        }
        Flow {
            Layout.maximumWidth: 400
            Layout.preferredWidth: Math.min(400, 30 * bar.tool.filaments.length)
            spacing: 4

            Repeater {
                model: bar.tool.filaments

                ColorSwatch {
                    required property int index
                    required property string modelData

                    objectName: `value:${filamentRow.modelData.id}:${index + 1}`
                    name: qsTr("Filament %1").arg(index + 1)
                    color: modelData
                    number: index + 1
                    isCurrent: bar.tool.values[filamentRow.modelData.id] === index + 1
                    onClicked: bar.tool.setValue(filamentRow.modelData.id, index + 1)
                }
            }
        }
    }

    ColorDialog {
        id: colorDialog

        property string setting

        title: qsTr("Choose a Color")
        onAccepted: bar.tool.setValue(setting, selectedColor)
    }

    ColumnLayout {
        spacing: 6

        Label {
            objectName: "pluginToolTitle"
            Layout.fillWidth: true
            Layout.preferredWidth: 520
            elide: Text.ElideRight
            textFormat: Text.PlainText
            font.bold: true
            text: bar.tool.title
        }
        Label {
            Layout.fillWidth: true
            Layout.preferredWidth: 520
            visible: text !== ""
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            opacity: 0.8
            text: bar.tool.about
        }
        FocusScope {
            id: settings

            Layout.fillWidth: true
            visible: bar.tool.fields.length > 0
            // Tools with very many settings scroll, so that the model stays in sight.
            implicitHeight: Math.min(160, rows.implicitHeight)

            Flickable {
                id: scroller

                anchors.fill: parent
                contentHeight: rows.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    policy: scroller.contentHeight > scroller.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                }

                Flow {
                    id: rows

                    width: scroller.width - 12
                    spacing: 10

                    Repeater {
                        model: bar.tool.fields

                        delegate: Loader {
                            id: field

                            required property var modelData

                            HelpTip {
                                text: field.modelData.about
                                // A box to tick has its own.
                                isQuiet: field.modelData.kind === "switch"
                            }

                            sourceComponent: ({
                                    "number": numberSetting,
                                    "switch": switchSetting,
                                    "choice": choiceSetting,
                                    "text": textSetting,
                                    "color": colorSetting,
                                    "filament": filamentSetting
                                })[modelData.kind]

                            Component {
                                id: numberSetting

                                NumberSetting {
                                    modelData: field.modelData
                                }
                            }
                            Component {
                                id: switchSetting

                                SwitchSetting {
                                    modelData: field.modelData
                                }
                            }
                            Component {
                                id: choiceSetting

                                ChoiceSetting {
                                    modelData: field.modelData
                                }
                            }
                            Component {
                                id: textSetting

                                TextSetting {
                                    modelData: field.modelData
                                }
                            }
                            Component {
                                id: colorSetting

                                ColorSetting {
                                    modelData: field.modelData
                                }
                            }
                            Component {
                                id: filamentSetting

                                FilamentSetting {
                                    modelData: field.modelData
                                }
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            spacing: 8

            ProgressBar {
                objectName: "pluginToolProgress"
                Layout.preferredWidth: 120
                visible: bar.tool.isWorking
                value: bar.tool.progress
                Accessible.name: qsTr("Progress")
            }
            Label {
                id: message

                objectName: "pluginToolText"
                Layout.fillWidth: true
                Layout.preferredWidth: 280
                wrapMode: Text.Wrap
                maximumLineCount: 6
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: {
                    if (bar.tool.problem !== "")
                        return bar.tool.problem;
                    return bar.tool.isWorking ? qsTr("Working…") : [bar.tool.summary, bar.tool.warnings].join("\n").trim();
                }
            }
            PushButton {
                objectName: "pluginToolCancel"
                focusPolicy: Qt.TabFocus
                text: qsTr("Cancel")
                onClicked: bar.tool.isActive = false
            }
            PushButton {
                objectName: "pluginToolApply"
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

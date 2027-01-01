pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Lists the plugins, and lets the user turn them on and off, install and remove them.
ColumnLayout {
    id: page

    required property PluginDialog pluginDialog

    spacing: 8

    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Plugins open and export files, and bring tools. 3MF doesn't need one.")
    }

    Flickable {
        id: flickable

        Layout.fillWidth: true
        Layout.fillHeight: true
        contentHeight: content.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: flickable.contentHeight > flickable.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }

        Column {
            id: content

            width: flickable.width - 16
            spacing: 10

            Repeater {
                model: Plugins.items
                delegate: RowLayout {
                    id: row

                    required property var modelData

                    objectName: "plugin " + modelData.id
                    width: content.width
                    spacing: 8

                    TickBox {
                        objectName: "enabledBox"
                        Layout.alignment: Qt.AlignTop
                        tip: qsTr("Files that only this plugin can read can't be opened while it is off, and its tools are gone.")
                        need: qsTr("This plugin is for another version of Mulciber.")
                        enabled: row.modelData.fits
                        checked: row.modelData.isEnabled && row.modelData.fits
                        onToggled: Plugins.setEnabled(row.modelData.id, checked)
                        Accessible.name: qsTr("Use %1").arg(row.modelData.name)
                    }
                    Column {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            width: parent.width
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.bold: true
                            text: qsTr("%1 %2").arg(row.modelData.name).arg(row.modelData.version)
                        }
                        Label {
                            width: parent.width
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            opacity: 0.8
                            text: qsTr("By %1. License: %2").arg(row.modelData.author || qsTr("unknown")).arg(row.modelData.license || qsTr("unknown"))
                        }
                        Label {
                            width: parent.width
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                            opacity: 0.8
                            text: row.modelData.fits ? row.modelData.abilities : qsTr("It is for another version of Mulciber, so it isn't used.")
                        }
                    }
                    Label {
                        visible: row.modelData.isIncluded
                        opacity: 0.8
                        text: qsTr("Comes with Mulciber")
                    }
                    PushButton {
                        objectName: "removeButton"
                        visible: !row.modelData.isIncluded
                        text: qsTr("Remove…")
                        tip: qsTr("Removes the plugin from this computer.")
                        onClicked: page.pluginDialog.askToRemove(row.modelData.id, row.modelData.name)
                        Accessible.name: qsTr("Remove %1").arg(row.modelData.name)
                    }
                }
            }

            Label {
                visible: contestList.count > 0
                topPadding: 8
                font.bold: true
                text: qsTr("Formats that several plugins know")
            }
            Repeater {
                id: contestList

                model: Plugins.contests
                delegate: RowLayout {
                    id: contest

                    required property var modelData

                    readonly property string name: modelData.isExport ? qsTr("Export .%1 with").arg(modelData.extension) : qsTr("Open .%1 with").arg(modelData.extension)

                    width: content.width
                    spacing: 12

                    Label {
                        Layout.preferredWidth: 160
                        text: contest.name
                    }
                    ComboBox {
                        objectName: (contest.modelData.isExport ? "export " : "open ") + contest.modelData.extension
                        Layout.preferredWidth: 300
                        // The first is the one in use.
                        model: contest.modelData.names
                        onActivated: index => Plugins.choose(contest.modelData.isExport, contest.modelData.extension, contest.modelData.ids[index])
                        Accessible.name: contest.name
                    }
                }
            }
        }
    }

    RowLayout {
        spacing: 12

        PushButton {
            objectName: "installPluginButton"
            enabled: !Plugins.isUnpacking
            text: qsTr("Install…")
            tip: qsTr("Adds a plugin from a file.")
            need: qsTr("Another one is being installed.")
            onClicked: page.pluginDialog.choose()
            Accessible.name: qsTr("Install a plugin")
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: Plugins.isUnpacking ? qsTr("Reading the plugin…") : qsTr("You can also drop a .mulciberplugin file on the window.")
        }
    }
}

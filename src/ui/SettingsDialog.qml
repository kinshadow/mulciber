pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Changes take effect at once.
Dialog {
    id: dialog

    required property ProfileDialog profileDialog
    required property PluginDialog pluginDialog

    anchors.centerIn: Overlay.overlay
    // Never wider than the window.
    width: Math.min(controlsPage.isTrying && tabs.currentIndex === 2 ? 1120 : 880, parent.width - 20)
    height: 560
    modal: true
    title: qsTr("Settings")
    onClosed: controlsPage.isTrying = false
    standardButtons: Dialog.Close

    function openControls() {
        tabs.currentIndex = 2;
        open();
    }

    function openPlugins() {
        tabs.currentIndex = 5;
        open();
    }

    function openSlicer() {
        tabs.currentIndex = 7;
        open();
    }

    component SpeedRow: RowLayout {
        id: speedRow

        required property string name
        required property double speed

        signal chosen(double speed)

        spacing: 12

        Label {
            Layout.preferredWidth: 60
            text: speedRow.name
        }
        Slider {
            Layout.fillWidth: true
            // In steps of a quarter of a doubling, so that 1 is in the middle.
            from: -2
            to: 2
            stepSize: 0.25
            snapMode: Slider.SnapAlways
            value: Math.log2(speedRow.speed)
            onMoved: speedRow.chosen(Math.round(Math.pow(2, value) * 100) / 100)
            Accessible.name: speedRow.name
        }
        Label {
            Layout.preferredWidth: 50
            horizontalAlignment: Text.AlignRight
            text: qsTr("%1×").arg(speedRow.speed.toLocaleString(Qt.locale(), "f", 2))
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        TabBar {
            id: tabs

            objectName: "settingsTabs"
            Layout.fillWidth: true

            TabButton {
                text: qsTr("General")
            }
            TabButton {
                text: qsTr("Moving the View")
            }
            TabButton {
                text: qsTr("Controls")
            }
            TabButton {
                text: qsTr("Profile")
            }
            TabButton {
                text: qsTr("Updates")
            }
            TabButton {
                text: qsTr("Plugins")
            }
            TabButton {
                text: qsTr("Colors")
            }
            TabButton {
                text: qsTr("Slicer")
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabs.currentIndex

            ColumnLayout {
                spacing: 12

                RowLayout {
                    spacing: 12

                    Label {
                        text: qsTr("Light or dark")
                    }
                    ComboBox {
                        objectName: "appearanceBox"
                        Layout.preferredWidth: 200
                        // In the order of Appearance in core/profile/settings.h.
                        model: [qsTr("Same as the system"), qsTr("Light"), qsTr("Dark")]
                        currentIndex: UserSettings.appearance
                        onActivated: index => UserSettings.appearance = index
                        Accessible.name: qsTr("Light or dark")
                    }
                }
                RowLayout {
                    spacing: 12

                    Label {
                        text: qsTr("Show lengths in")
                    }
                    ComboBox {
                        objectName: "unitsBox"
                        Layout.preferredWidth: 200
                        // In the order of LengthUnit in core/profile/settings.h.
                        model: [qsTr("Millimeters"), qsTr("Inches")]
                        currentIndex: UserSettings.units
                        onActivated: index => UserSettings.units = index
                        Accessible.name: qsTr("Show lengths in")
                    }
                }
                TickBox {
                    text: qsTr("Show faults on the model")
                    checked: UserSettings.showFaults
                    onToggled: UserSettings.showFaults = checked
                }
                RowLayout {
                    spacing: 12

                    Label {
                        text: qsTr("Memory for undo, in MB")
                    }
                    SpinBox {
                        objectName: "undoMemoryBox"
                        editable: true
                        from: UserSettings.minimumUndoMemoryMib
                        to: UserSettings.maximumUndoMemoryMib
                        stepSize: 256
                        value: UserSettings.undoMemoryMib
                        onValueModified: UserSettings.undoMemoryMib = value
                        Accessible.name: qsTr("Memory for undo, in MB")
                    }
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("If undo needs more, the oldest steps can no longer be undone.")
                }
                RowLayout {
                    spacing: 12

                    TickBox {
                        objectName: "repairMemoryLimitBox"
                        text: qsTr("Limit memory for repairs to about, in MB")
                        checked: UserSettings.repairMemoryMib > 0
                        onToggled: UserSettings.repairMemoryMib = checked ? repairMemoryBox.value : 0
                    }
                    SpinBox {
                        id: repairMemoryBox

                        objectName: "repairMemoryBox"
                        editable: true
                        enabled: UserSettings.repairMemoryMib > 0
                        from: UserSettings.minimumRepairMemoryMib
                        to: UserSettings.maximumRepairMemoryMib
                        stepSize: 256
                        value: UserSettings.repairMemoryMib > 0 ? UserSettings.repairMemoryMib : Math.min(4096, to)
                        onValueModified: UserSettings.repairMemoryMib = value
                        Accessible.name: qsTr("Limit memory for repairs to about, in MB")
                    }
                }
                TickBox {
                    objectName: "warnAboutRepairMemoryBox"
                    text: qsTr("Ask before a repair that may need more memory than is free")
                    checked: UserSettings.warnAboutRepairMemory
                    onToggled: UserSettings.warnAboutRepairMemory = checked
                }
                RowLayout {
                    spacing: 12

                    Label {
                        text: qsTr("Move in steps of")
                    }
                    NumberField {
                        objectName: "snapDistanceField"
                        name: qsTr("Move in steps of")
                        value: UserSettings.snapDistance / UserSettings.unitMillimeters
                        decimals: UserSettings.unitDecimals
                        onEntered: number => UserSettings.snapDistance = number * UserSettings.unitMillimeters
                        onEscaped: dialog.close()
                    }
                    Label {
                        text: qsTr("%1, and turn in steps of").arg(UserSettings.unitName)
                    }
                    NumberField {
                        objectName: "snapAngleField"
                        name: qsTr("Turn in steps of")
                        value: UserSettings.snapAngle
                        decimals: 1
                        onEntered: number => UserSettings.snapAngle = number
                        onEscaped: dialog.close()
                    }
                    Label {
                        text: "°"
                    }
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("For dragging. 0 allows any amount.")
                }
                Item {
                    Layout.fillHeight: true
                }
            }

            ColumnLayout {
                spacing: 8

                RowLayout {
                    spacing: 12

                    Label {
                        text: qsTr("Orbit around")
                    }
                    ComboBox {
                        objectName: "orbitCenterBox"
                        Layout.preferredWidth: 300
                        // In the order of OrbitCenter in core/profile/settings.h.
                        model: [qsTr("The selection, or else the pointer"), qsTr("The point under the pointer"), qsTr("The middle of the view")]
                        currentIndex: UserSettings.orbitCenter
                        onActivated: index => UserSettings.orbitCenter = index
                        Accessible.name: qsTr("Orbit around")
                    }
                }
                RowLayout {
                    spacing: 12

                    Label {
                        text: qsTr("Scrolling means")
                    }
                    ComboBox {
                        objectName: "scrollMeansBox"
                        Layout.preferredWidth: 300
                        // In the order of ScrollMeans in core/input/scrolling.h.
                        model: [qsTr("Detect"), qsTr("Mouse wheel: zoom"), qsTr("Trackpad: orbit, Shift to pan")]
                        currentIndex: UserSettings.scrollMeans
                        onActivated: index => UserSettings.scrollMeans = index
                        Accessible.name: qsTr("Scrolling means")
                    }
                }
                Label {
                    Layout.topMargin: 8
                    font.bold: true
                    text: qsTr("Speed")
                }
                SpeedRow {
                    Layout.fillWidth: true
                    name: qsTr("Orbit")
                    speed: UserSettings.orbitSpeed
                    onChosen: speed => UserSettings.orbitSpeed = speed
                }
                SpeedRow {
                    Layout.fillWidth: true
                    name: qsTr("Pan")
                    speed: UserSettings.panSpeed
                    onChosen: speed => UserSettings.panSpeed = speed
                }
                SpeedRow {
                    Layout.fillWidth: true
                    name: qsTr("Zoom")
                    speed: UserSettings.zoomSpeed
                    onChosen: speed => UserSettings.zoomSpeed = speed
                }
                Label {
                    Layout.topMargin: 8
                    font.bold: true
                    text: qsTr("Reverse the mouse and trackpad")
                }
                GridLayout {
                    columns: 2
                    columnSpacing: 24

                    TickBox {
                        text: qsTr("Orbit left and right")
                        checked: UserSettings.reverseOrbitHorizontal
                        onToggled: UserSettings.reverseOrbitHorizontal = checked
                    }
                    TickBox {
                        text: qsTr("Orbit up and down")
                        checked: UserSettings.reverseOrbitVertical
                        onToggled: UserSettings.reverseOrbitVertical = checked
                    }
                    TickBox {
                        text: qsTr("Pan")
                        checked: UserSettings.reversePan
                        onToggled: UserSettings.reversePan = checked
                    }
                    TickBox {
                        objectName: "reverseZoomBox"
                        text: qsTr("Zoom")
                        checked: UserSettings.reverseZoom
                        onToggled: UserSettings.reverseZoom = checked
                    }
                }
                Item {
                    Layout.fillHeight: true
                }
            }

            ControlsPage {
                id: controlsPage

                profileDialog: dialog.profileDialog
            }

            ColumnLayout {
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("All your settings are in one file. Copy it to have the same settings on another computer.")
                }
                TextField {
                    objectName: "profilePath"
                    Layout.fillWidth: true
                    visible: text !== ""
                    readOnly: true
                    selectByMouse: true
                    text: UserSettings.path
                    Accessible.name: qsTr("Settings file")
                }
                Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    wrapMode: Text.Wrap
                    text: UserSettings.pathReason
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: UserSettings.state
                }
                RowLayout {
                    visible: UserSettings.path !== ""

                    PushButton {
                        text: qsTr("Open Folder")
                        tip: qsTr("Shows the file with your settings in its folder.")
                        onClicked: UserSettings.showFile()
                    }
                    PushButton {
                        text: qsTr("Copy Path")
                        tip: qsTr("Copies where the file is, to paste it somewhere.")
                        onClicked: UserSettings.copyPath()
                    }
                }
                RowLayout {
                    PushButton {
                        objectName: "exportSettingsButton"
                        text: qsTr("Export…")
                        tip: qsTr("Writes settings to a file, for another computer or as a backup.")
                        onClicked: dialog.profileDialog.chooseExport()
                        Accessible.name: qsTr("Export settings")
                    }
                    PushButton {
                        text: qsTr("Import…")
                        tip: qsTr("Reads settings from such a file. You choose which.")
                        onClicked: dialog.profileDialog.chooseImport()
                        Accessible.name: qsTr("Import settings")
                    }
                    PushButton {
                        objectName: "resetSettingsButton"
                        text: qsTr("Reset…")
                        tip: qsTr("Goes back to the usual settings. You choose which.")
                        onClicked: dialog.profileDialog.chooseReset()
                        Accessible.name: qsTr("Reset settings")
                    }
                }
                Label {
                    visible: noteList.count > 0
                    font.bold: true
                    text: qsTr("Not understood, so the default is used")
                }
                ListView {
                    id: noteList

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: UserSettings.notes
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Label {
                        required property string modelData

                        width: ListView.view.width
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: modelData
                    }
                }
            }

            ColumnLayout {
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    wrapMode: Text.Wrap
                    text: Updates.whyNot
                }
                TickBox {
                    objectName: "checkForUpdatesBox"
                    enabled: Updates.whyNot === ""
                    text: qsTr("Look for updates once a day")
                    need: Updates.whyNot
                    checked: UserSettings.checkForUpdates
                    onToggled: UserSettings.checkForUpdates = checked
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Mulciber asks GitHub whether there is a new version. Nothing about you or your files is sent.")
                }
                TickBox {
                    objectName: "downloadUpdatesBox"
                    enabled: Updates.canInstall && UserSettings.checkForUpdates
                    text: qsTr("Download updates without asking. Installing always asks")
                    need: Updates.whyNot !== "" ? Updates.whyNot : qsTr("Look for updates first.")
                    checked: UserSettings.downloadUpdates
                    onToggled: UserSettings.downloadUpdates = checked
                }
                TickBox {
                    objectName: "offerPreviewsBox"
                    enabled: Updates.whyNot === ""
                    text: qsTr("Offer previews too. There are only previews before version 1.0")
                    need: Updates.whyNot
                    checked: UserSettings.offerPreviews
                    onToggled: UserSettings.offerPreviews = checked
                }
                Item {
                    Layout.fillHeight: true
                }
            }

            PluginsPage {
                objectName: "pluginsPage"
                pluginDialog: dialog.pluginDialog
            }

            ColorsPage {
                objectName: "colorsPage"
            }

            ColumnLayout {
                SlicerSettings {
                    objectName: "slicerSettings"
                    Layout.fillWidth: true
                    onEscaped: dialog.close()
                }
                Item {
                    Layout.fillHeight: true
                }
            }
        }
    }
}

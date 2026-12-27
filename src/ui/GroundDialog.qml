pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How the ground of design looks, and where its origin is. Changes take effect at once.
Dialog {
    id: dialog

    required property DocumentModel document

    // The user wants to click where the origin should be.
    signal placingChosen

    anchors.centerIn: Overlay.overlay
    width: 480
    modal: true
    title: qsTr("Ground Settings")
    standardButtons: Dialog.Close

    component Heading: Label {
        Layout.topMargin: 6
        font.bold: true
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("The ground is what you see in design. Print preview has plates instead.")
        }

        Heading {
            text: qsTr("Origin")
        }
        ButtonGroup {
            id: originGroup
        }
        RadioButton {
            objectName: "cornerButton"
            text: qsTr("In the front left corner of the first plate")
            checked: !dialog.document.hasPlacedOrigin && !UserSettings.originInMiddle
            ButtonGroup.group: originGroup
            onClicked: {
                UserSettings.originInMiddle = false;
                dialog.document.resetOrigin();
                checked = Qt.binding(() => !dialog.document.hasPlacedOrigin && !UserSettings.originInMiddle);
            }
        }
        RadioButton {
            objectName: "middleButton"
            text: qsTr("In the middle of the first plate")
            checked: !dialog.document.hasPlacedOrigin && UserSettings.originInMiddle
            ButtonGroup.group: originGroup
            onClicked: {
                UserSettings.originInMiddle = true;
                dialog.document.resetOrigin();
                checked = Qt.binding(() => !dialog.document.hasPlacedOrigin && UserSettings.originInMiddle);
            }
        }
        RowLayout {
            spacing: 8

            RadioButton {
                objectName: "placedButton"
                enabled: dialog.document.hasPlacedOrigin
                text: qsTr("At a point of this document")
                checked: dialog.document.hasPlacedOrigin
                ButtonGroup.group: originGroup
            }
            Button {
                objectName: "placeButton"
                enabled: UserSettings.designMode
                text: qsTr("Choose the Point…")
                onClicked: dialog.placingChosen()
            }
        }

        Heading {
            text: qsTr("Grid")
        }
        CheckBox {
            objectName: "groundGridBox"
            text: qsTr("On the ground")
            checked: UserSettings.showGroundGrid
            onToggled: UserSettings.showGroundGrid = checked
        }
        CheckBox {
            objectName: "frontGridBox"
            text: qsTr("Upright, seen from the front")
            checked: UserSettings.showFrontGrid
            onToggled: UserSettings.showFrontGrid = checked
        }
        CheckBox {
            objectName: "sideGridBox"
            text: qsTr("Upright, seen from the side")
            checked: UserSettings.showSideGrid
            onToggled: UserSettings.showSideGrid = checked
        }
        RowLayout {
            spacing: 8

            CheckBox {
                objectName: "fixedStepBox"
                text: qsTr("A line every")
                checked: UserSettings.groundStep > 0
                onToggled: UserSettings.groundStep = checked ? 10 * UserSettings.unitMillimeters / (UserSettings.unitMillimeters === 1 ? 1 : 10) : 0
            }
            NumberField {
                objectName: "groundStepField"
                enabled: UserSettings.groundStep > 0
                name: qsTr("Step of the grid")
                value: UserSettings.groundStep / UserSettings.unitMillimeters
                decimals: UserSettings.unitDecimals
                onEntered: number => {
                    if (number > 0)
                        UserSettings.groundStep = number * UserSettings.unitMillimeters;
                    // The binding has the old value if it wasn't used.
                    Qt.callLater(show);
                }
                onEscaped: dialog.close()
            }
            Label {
                text: qsTr("%1. Otherwise the step follows the zoom.").arg(UserSettings.unitName)
            }
        }
        CheckBox {
            objectName: "snapsToGridBox"
            text: qsTr("Snap to its lines when moving, also on plates")
            checked: UserSettings.snapsToGrid
            onToggled: UserSettings.snapsToGrid = checked
        }

        Heading {
            text: qsTr("Axes")
        }
        CheckBox {
            objectName: "axesShownBox"
            text: qsTr("Lines")
            checked: UserSettings.showAxes
            onToggled: UserSettings.showAxes = checked
        }
        CheckBox {
            objectName: "axisLabelsBox"
            text: qsTr("Letters and distances")
            checked: UserSettings.showAxisLabels
            onToggled: UserSettings.showAxisLabels = checked
        }
        CheckBox {
            objectName: "originShownBox"
            text: qsTr("A mark at the origin")
            checked: UserSettings.showOrigin
            onToggled: UserSettings.showOrigin = checked
        }
    }
}

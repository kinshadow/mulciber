pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The settings of the selected primitive.
FocusScope {
    id: panel

    required property DocumentModel document

    // The user is done with the keyboard here.
    signal escaped

    // From PartRole in core/document/document.h.
    readonly property int holeRole: 1

    // True while a number is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: activeFocus

    implicitHeight: rows.implicitHeight
    implicitWidth: rows.implicitWidth

    ColumnLayout {
        id: rows

        anchors.fill: parent
        spacing: 4

        Label {
            font.bold: true
            text: panel.document.selectedPartRole === panel.holeRole ? qsTr("Hole") : qsTr("Shape")
        }

        Repeater {
            model: [qsTr("Width"), qsTr("Depth"), qsTr("Height")]

            Row {
                id: sizeRow

                required property string modelData
                required property int index

                Layout.fillWidth: true
                spacing: 8

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 90
                    text: sizeRow.modelData
                }
                NumberField {
                    objectName: "primitiveSize" + sizeRow.index
                    name: sizeRow.modelData
                    value: (panel.document.primitiveSize[sizeRow.index] ?? 0) / UserSettings.unitMillimeters
                    decimals: UserSettings.unitDecimals
                    onEntered: number => panel.document.setPrimitiveSize(sizeRow.index, number * UserSettings.unitMillimeters)
                    onEscaped: panel.escaped()
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: UserSettings.unitName
                }
            }
        }

        Row {
            visible: panel.document.primitiveWall > 0
            spacing: 8

            Label {
                anchors.verticalCenter: parent.verticalCenter
                width: 90
                text: qsTr("Wall")
            }
            NumberField {
                objectName: "primitiveWall"
                name: qsTr("Wall")
                value: panel.document.primitiveWall / UserSettings.unitMillimeters
                decimals: UserSettings.unitDecimals
                onEntered: number => panel.document.setPrimitiveWall(number * UserSettings.unitMillimeters)
                onEscaped: panel.escaped()
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: UserSettings.unitName
            }
        }

        Row {
            visible: panel.document.primitiveSides > 0
            spacing: 8

            Label {
                anchors.verticalCenter: parent.verticalCenter
                width: 90
                text: qsTr("Smoothness")
            }
            NumberField {
                objectName: "primitiveSides"
                name: qsTr("Smoothness")
                value: panel.document.primitiveSides
                decimals: 0
                onEntered: number => panel.document.setPrimitiveSides(Math.round(Math.min(Math.max(number, 0), 1000)))
                onEscaped: panel.escaped()
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("sides")
            }
        }
    }
}

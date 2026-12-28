import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Whether objects stand by themselves.
Pane {
    id: bar

    required property BalanceTool tool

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
                text: qsTr("Center of mass")
                font.bold: true
            }
            Label {
                objectName: "balanceText"
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: bar.tool.isWorking ? qsTr("Checking…") : bar.tool.fallingCount > 0 ? qsTr("⚠ %n object(s) would fall over", "", bar.tool.fallingCount) : ""
            }
            Button {
                objectName: "closeBalanceButton"
                focusPolicy: Qt.TabFocus
                text: qsTr("Close")
                onClicked: bar.tool.isActive = false

                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: qsTr("Weights are as if objects were solid. With little infill, they differ.")
            }
        }

        LineList {
            objectName: "balanceList"
            Layout.fillWidth: true
            lines: bar.tool.lines
        }
    }
}

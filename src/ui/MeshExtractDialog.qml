import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Asks how to extract what is selected in a mesh (AE4, AE5, AE13).
Dialog {
    id: dialog

    required property MeshEditTool tool

    readonly property bool hasLooseEnds: tool.kind === MeshEditTool.Vertices || tool.kind === MeshEditTool.Edges
    // Why nothing can be extracted this way, or nothing.
    readonly property string obstacle: {
        if (!visible)
            return "";
        if (tool.extractCount === 0)
            return qsTr("No triangle is completely selected. Take the triangles around it too, or select more.");
        if (tool.extractsAll && !tool.keepsOriginal)
            return qsTr("This is the whole mesh, so nothing would be left. Leave the original in place, or select less.");
        return "";
    }

    anchors.centerIn: Overlay.overlay
    width: 480
    modal: true
    focus: true
    title: qsTr("Extract %1").arg(tool.summary)
    onAccepted: tool.extract()

    ColumnLayout {
        width: parent.width
        spacing: 4

        Label {
            text: qsTr("Make of it:")
        }
        ChoiceButton {
            objectName: "extractObject"
            text: qsTr("A new object")
            tip: qsTr("It stays in the same place, and can then be moved by itself.")
            checked: !dialog.tool.extractsParts
            onToggled: dialog.tool.extractsParts = false
        }
        ChoiceButton {
            objectName: "extractPart"
            text: qsTr("A new part of the same object")
            tip: qsTr("It keeps moving with the rest.")
            checked: dialog.tool.extractsParts
            onToggled: dialog.tool.extractsParts = true
        }
        TickBox {
            objectName: "extractDivided"
            Layout.topMargin: 8
            text: qsTr("One for each separate piece")
            tip: qsTr("What isn't connected becomes several objects or parts.")
            checked: dialog.tool.dividesGroups
            onToggled: dialog.tool.dividesGroups = checked
        }
        TickBox {
            objectName: "extractKeeps"
            text: qsTr("Leave the original in place")
            tip: qsTr("Makes a copy, and changes nothing in the mesh.")
            checked: dialog.tool.keepsOriginal
            onToggled: dialog.tool.keepsOriginal = checked
        }
        TickBox {
            objectName: "extractCloses"
            visible: dialog.tool.kind !== MeshEditTool.Shells
            text: qsTr("Close the openings that this makes")
            tip: qsTr("Fills them on both sides, so that solids stay solids. Holes that were there before stay open.")
            checked: dialog.tool.closesCuts
            onToggled: dialog.tool.closesCuts = checked
        }
        TickBox {
            objectName: "extractTouching"
            visible: dialog.hasLooseEnds
            text: qsTr("Take the triangles around it too")
            tip: qsTr("Otherwise only triangles whose corners are all selected.")
            checked: dialog.tool.takesTouching
            onToggled: dialog.tool.takesTouching = checked
        }
        Label {
            objectName: "extractObstacle"
            Layout.fillWidth: true
            Layout.topMargin: 8
            visible: text !== ""
            wrapMode: Text.Wrap
            text: dialog.obstacle
        }
    }

    footer: DialogButtonBox {
        PushButton {
            objectName: "extractButton"
            text: qsTr("Extract")
            tip: qsTr("Can be undone in one step.")
            enabled: dialog.obstacle === ""
            need: dialog.obstacle
            onClicked: dialog.accept()
        }
        PushButton {
            text: qsTr("Cancel")
            onClicked: dialog.reject()
        }
    }
}

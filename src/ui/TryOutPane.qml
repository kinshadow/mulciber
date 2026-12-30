import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A sample to try inputs on, which says what each did. The user's document isn't touched.
ColumnLayout {
    id: pane

    required property ControlsModel table

    // What was done last, and what it does. Empty at first.
    property string input
    property string action

    spacing: 8

    function show(newInput: string) {
        input = newInput;
        action = table.ownerOf(newInput);
    }

    SystemPalette {
        id: colors
    }

    DocumentModel {
        id: sample

        Component.onCompleted: {
            becomeSample();
            view.zoomToFit();
        }
    }

    Viewport {
        id: view

        objectName: "sampleView"
        Layout.fillWidth: true
        Layout.fillHeight: true
        activeFocusOnTab: true
        document: sample
        selectionColor: ViewColors.selection
        edgeColor: Qt.alpha(ViewColors.ink, 0.6)
        backgroundColor: ViewColors.background
        gridColor: ViewColors.grid
        objectColor: ViewColors.object
        xAxisColor: ViewColors.xAxis
        yAxisColor: ViewColors.yAxis
        zAxisColor: ViewColors.zAxis
        activeHandleColor: ViewColors.ink
        Component.onCompleted: forceActiveFocus()

        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("Sample for trying out controls")
        Accessible.description: said.text

        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.width: view.activeFocus ? 2 : 1
            border.color: view.activeFocus ? colors.highlight : colors.mid
        }
        Rectangle {
            x: view.selectionBox.x
            y: view.selectionBox.y
            width: view.selectionBox.width
            height: view.selectionBox.height
            visible: width > 0 && height > 0
            color: Qt.alpha(colors.highlight, 0.2)
            border.color: colors.highlight
        }
    }

    InputCatcher {
        watched: view
        onCaught: input => {
            pane.show(input);
            // The view does by itself what the mouse says.
            if (isKey && pane.action !== "" && Controls.viewActions.includes(pane.action))
                view.trigger(pane.action);
        }
        onRefused: {
            pane.input = "";
            pane.action = "";
        }
    }

    Label {
        id: said

        objectName: "sampleSays"
        Layout.fillWidth: true
        Layout.minimumHeight: 3 * lineHeight * font.pixelSize
        wrapMode: Text.Wrap
        text: {
            if (pane.input === "")
                return qsTr("Move the view, click, and press keys here to see what they do.");
            const what = pane.table.textOf(pane.input);
            if (pane.action === "")
                return qsTr("%1 does nothing.").arg(what);
            const name = pane.table.nameOf(pane.action);
            return view.worksOnSample(pane.action) ? qsTr("%1: %2").arg(what).arg(name) : qsTr("%1: %2. This isn't done here.").arg(what).arg(name);
        }
    }
}

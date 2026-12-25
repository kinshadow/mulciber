pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window

    // If more than 0, measures the drawing speed with this many triangles.
    property int benchmarkTriangles: 0

    // Opened at the start, unless empty.
    property url initialFile

    // Read by --self-check.
    readonly property alias graphicsApi: status.api

    // False if there is no graphics driver. Qt Quick then draws without one, but the viewport can't.
    readonly property alias viewportAvailable: status.hasDriver

    width: 1100
    height: 750
    minimumWidth: 960
    minimumHeight: 600
    visible: true
    title: documentModel.fileName === "" ? Application.displayName : qsTr("%1 – %2").arg(documentModel.fileName).arg(Application.displayName)

    Component.onCompleted: {
        if (benchmarkTriangles > 0) {
            documentModel.addTestSphere(benchmarkTriangles);
            viewport.zoomToFit();
            benchmark.start(viewport);
        }
        if (initialFile.toString() !== "")
            documentModel.open(initialFile);
    }

    function openAfterAsking(file: url) {
        if (documentModel.hasChanges) {
            discardDialog.file = file;
            discardDialog.open();
        } else {
            documentModel.open(file);
        }
    }

    DocumentModel {
        id: documentModel

        onOpened: notice => noticeBar.text = notice
        onOpenFailed: message => {
            errorDialog.message = message;
            errorDialog.open();
        }
    }

    // Every shortcut comes from the table of actions.
    Instantiator {
        model: Controls.viewActions

        Shortcut {
            required property string modelData

            sequences: Controls.shortcuts(modelData)
            enabled: window.viewportAvailable && !errorDialog.visible && !discardDialog.visible && (modelData !== "select.clear" || documentModel.selectedCount > 0)
            onActivated: viewport.trigger(modelData)
        }
    }

    FileDialog {
        id: openDialog

        nameFilters: [qsTr("3MF files (*.3mf)"), qsTr("All files (*)")]
        onAccepted: window.openAfterAsking(selectedFile)
    }

    Dialog {
        id: discardDialog

        property url file

        anchors.centerIn: Overlay.overlay
        width: 400
        modal: true
        title: qsTr("Discard your changes?")
        standardButtons: Dialog.Discard | Dialog.Cancel
        onDiscarded: {
            close();
            documentModel.open(file);
        }

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: qsTr("Opening another file removes what you have added. It can't be saved yet.")
        }
    }

    Dialog {
        id: errorDialog

        property string message

        objectName: "errorDialog"
        anchors.centerIn: Overlay.overlay
        width: 460
        modal: true
        title: qsTr("The file wasn't opened")
        standardButtons: Dialog.Ok

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: errorDialog.message
        }
    }

    ViewportBenchmark {
        id: benchmark
    }

    SystemPalette {
        id: systemPalette
    }

    Action {
        id: openAction

        text: qsTr("&Open…")
        shortcut: StandardKey.Open
        onTriggered: openDialog.open()
    }

    Action {
        id: addBoxAction

        text: qsTr("&Box")
        onTriggered: documentModel.addBox()
    }

    Action {
        id: undoAction

        text: documentModel.undoName === "" ? qsTr("&Undo") : qsTr("&Undo %1").arg(documentModel.undoName)
        shortcut: StandardKey.Undo
        enabled: documentModel.undoName !== ""
        onTriggered: documentModel.undo()
    }

    Action {
        id: redoAction

        text: documentModel.redoName === "" ? qsTr("&Redo") : qsTr("&Redo %1").arg(documentModel.redoName)
        shortcut: StandardKey.Redo
        enabled: documentModel.redoName !== ""
        onTriggered: documentModel.redo()
    }

    Action {
        id: zoomToFitAction

        text: qsTr("&Zoom to Fit")
        enabled: window.viewportAvailable
        onTriggered: viewport.zoomToFit()
    }

    Action {
        id: showFaultsAction

        text: qsTr("Show F&aults")
        checkable: true
        checked: true
    }

    Action {
        id: quitAction

        text: qsTr("&Quit")
        shortcut: StandardKey.Quit
        onTriggered: Qt.quit()
    }

    component ViewItem: MenuItem {
        required property string actionId
        required property Viewport view

        enabled: view.visible
        onTriggered: view.trigger(actionId)
    }

    menuBar: MenuBar {
        Menu {
            title: qsTr("&File")

            MenuItem {
                action: openAction
            }
            MenuSeparator {}
            MenuItem {
                action: quitAction
            }
        }

        Menu {
            title: qsTr("&Edit")

            MenuItem {
                action: undoAction
            }
            MenuItem {
                action: redoAction
            }
            MenuSeparator {}
            ViewItem {
                text: qsTr("Select &All")
                actionId: "select.all"
                view: viewport
            }
            ViewItem {
                text: qsTr("&Clear Selection")
                actionId: "select.clear"
                view: viewport
            }
        }

        Menu {
            title: qsTr("&Insert")

            MenuItem {
                action: addBoxAction
            }
        }

        Menu {
            title: qsTr("&View")

            MenuItem {
                action: zoomToFitAction
            }
            ViewItem {
                text: qsTr("Zoom to &Selection")
                actionId: "view.zoom_to_selection"
                view: viewport
            }
            MenuItem {
                action: showFaultsAction
            }
            MenuSeparator {}
            ViewItem {
                text: qsTr("&Front")
                actionId: "view.front"
                view: viewport
            }
            ViewItem {
                text: qsTr("&Back")
                actionId: "view.back"
                view: viewport
            }
            ViewItem {
                text: qsTr("&Left")
                actionId: "view.left"
                view: viewport
            }
            ViewItem {
                text: qsTr("&Right")
                actionId: "view.right"
                view: viewport
            }
            ViewItem {
                text: qsTr("&Top")
                actionId: "view.top"
                view: viewport
            }
            ViewItem {
                text: qsTr("B&ottom")
                actionId: "view.bottom"
                view: viewport
            }
            ViewItem {
                text: qsTr("&Isometric")
                actionId: "view.isometric"
                view: viewport
            }
        }
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent

            ToolButton {
                action: openAction
                text: qsTr("Open")
            }
            ToolButton {
                objectName: "addBoxButton"
                action: addBoxAction
            }
            ToolButton {
                action: zoomToFitAction
            }
            Item {
                Layout.fillWidth: true
            }
            ToolButton {
                objectName: "undoButton"
                action: undoAction
                // The menu names the step. Here the width shouldn't change with it.
                text: qsTr("Undo")
            }
            ToolButton {
                action: redoAction
                text: qsTr("Redo")
            }
        }
    }

    footer: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12

            Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: {
                    if (benchmark.report !== "")
                        return benchmark.report;
                    if (window.benchmarkTriangles > 0)
                        return qsTr("Measuring…");
                    return qsTr("Objects: %1 · Triangles: %2").arg(documentModel.objectCount.toLocaleString(Qt.locale(), "f", 0)).arg(documentModel.triangleCount.toLocaleString(Qt.locale(), "f", 0));
                }
            }

            // Useful when a problem appears on only one platform.
            Label {
                id: status

                // Asked for here, because the window itself has no GraphicsInfo.
                readonly property bool hasDriver: GraphicsInfo.api !== GraphicsInfo.Software
                readonly property string api: {
                    switch (GraphicsInfo.api) {
                    case GraphicsInfo.Software:
                        return qsTr("Software");
                    case GraphicsInfo.OpenGL:
                        return "OpenGL";
                    case GraphicsInfo.Direct3D11:
                        return "Direct3D 11";
                    case GraphicsInfo.Direct3D12:
                        return "Direct3D 12";
                    case GraphicsInfo.Vulkan:
                        return "Vulkan";
                    case GraphicsInfo.Metal:
                        return "Metal";
                    default:
                        return qsTr("Unknown");
                    }
                }

                text: qsTr("Graphics: %1").arg(api)
            }
        }
    }

    Viewport {
        id: viewport

        objectName: "viewport"
        anchors.left: parent.left
        anchors.right: objectPanel.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        visible: window.viewportAvailable
        document: documentModel
        showFaults: showFaultsAction.checked
        selectionColor: systemPalette.highlight
        holeColor: "#e00000"
        crowdedEdgeColor: "#c000c0"
        backgroundColor: systemPalette.window
        gridColor: Qt.alpha(systemPalette.windowText, 0.35)
        objectColor: "#e08a3c"

        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("3D view")

        Rectangle {
            x: viewport.selectionBox.x
            y: viewport.selectionBox.y
            width: viewport.selectionBox.width
            height: viewport.selectionBox.height
            visible: width > 0 || height > 0
            color: Qt.alpha(systemPalette.highlight, 0.2)
            border.color: systemPalette.highlight
        }
    }

    ObjectPanel {
        id: objectPanel

        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 260
        document: documentModel
        onFaultChosen: row => viewport.zoomToFault(faults, row)
    }

    ColumnLayout {
        anchors.centerIn: viewport
        visible: window.viewportAvailable && documentModel.objectCount === 0 && documentModel.loadingName === ""
        spacing: 12

        Label {
            Layout.alignment: Qt.AlignHCenter
            font.pixelSize: 20
            text: qsTr("Drop a 3MF file here")
        }
        Button {
            Layout.alignment: Qt.AlignHCenter
            action: openAction
        }
    }

    Pane {
        anchors.centerIn: viewport
        visible: documentModel.loadingName !== ""
        width: 360

        ColumnLayout {
            anchors.fill: parent
            spacing: 12

            Label {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                text: qsTr("Opening %1").arg(documentModel.loadingName)
            }
            ProgressBar {
                Layout.fillWidth: true
                value: documentModel.loadingProgress
                Accessible.name: qsTr("Progress")
            }
            Button {
                Layout.alignment: Qt.AlignRight
                text: qsTr("Cancel")
                onClicked: documentModel.cancelOpening()
            }
        }
    }

    Pane {
        id: noticeBar

        property string text

        anchors.left: viewport.left
        anchors.right: viewport.right
        anchors.top: parent.top
        visible: text !== ""

        RowLayout {
            anchors.fill: parent

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: noticeBar.text
            }
            Button {
                text: qsTr("Close")
                onClicked: noticeBar.text = ""
            }
        }
    }

    DropArea {
        id: dropArea

        // The first dropped file that can be opened, or empty.
        property url file

        anchors.fill: parent
        onEntered: drag => {
            file = drag.urls.find(url => url.toString().toLowerCase().endsWith(".3mf")) ?? "";
        }
        onDropped: drop => {
            if (file.toString() !== "") {
                drop.accept();
                window.openAfterAsking(file);
            }
        }

        Rectangle {
            anchors.fill: parent
            visible: dropArea.containsDrag
            color: Qt.alpha(systemPalette.highlight, 0.25)
            border.color: systemPalette.highlight
            border.width: 3

            Label {
                anchors.centerIn: parent
                font.pixelSize: 20
                text: dropArea.file.toString() !== "" ? qsTr("Open this file") : qsTr("Only 3MF files can be opened so far")
            }
        }
    }

    Label {
        anchors.fill: parent
        anchors.margins: 24
        visible: !window.viewportAvailable
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        text: qsTr("The 3D view needs a graphics driver, and none is available.")
    }
}

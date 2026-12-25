import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window

    // If more than 0, measures the drawing speed with this many triangles.
    property int benchmarkTriangles: 0

    // Read by --self-check.
    readonly property alias graphicsApi: status.api

    // False if there is no graphics driver. Qt Quick then draws without one, but the viewport can't.
    readonly property alias viewportAvailable: status.hasDriver

    width: 1100
    height: 750
    minimumWidth: 960
    minimumHeight: 600
    visible: true
    title: Application.displayName

    Component.onCompleted: {
        if (benchmarkTriangles > 0) {
            documentModel.addTestSphere(benchmarkTriangles);
            viewport.zoomToFit();
            benchmark.start(viewport);
        }
    }

    DocumentModel {
        id: documentModel
    }

    ViewportBenchmark {
        id: benchmark
    }

    SystemPalette {
        id: systemPalette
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
        id: quitAction

        text: qsTr("&Quit")
        shortcut: StandardKey.Quit
        onTriggered: Qt.quit()
    }

    menuBar: MenuBar {
        Menu {
            title: qsTr("&File")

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
        }
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent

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
        anchors.fill: parent
        visible: window.viewportAvailable
        document: documentModel
        backgroundColor: systemPalette.window
        gridColor: Qt.alpha(systemPalette.windowText, 0.35)
        objectColor: "#e08a3c"

        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("3D view")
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

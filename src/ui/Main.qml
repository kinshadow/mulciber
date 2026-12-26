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

    // True once the initial file is open, if there is one. Read by --self-check.
    readonly property bool isReady: initialFile.toString() === "" || documentModel.objectCount > 0

    width: 1100
    height: 750
    minimumWidth: 960
    minimumHeight: 600
    visible: true
    // Without this, controls would keep the colors of the system.
    palette.window: UserSettings.usesOwnPalette ? systemPalette.window : undefined
    palette.active.windowText: UserSettings.usesOwnPalette ? systemPalette.windowText : undefined
    palette.inactive.windowText: UserSettings.usesOwnPalette ? systemPalette.windowText : undefined
    palette.base: UserSettings.usesOwnPalette ? systemPalette.base : undefined
    palette.active.text: UserSettings.usesOwnPalette ? systemPalette.text : undefined
    palette.inactive.text: UserSettings.usesOwnPalette ? systemPalette.text : undefined
    palette.button: UserSettings.usesOwnPalette ? systemPalette.button : undefined
    palette.active.buttonText: UserSettings.usesOwnPalette ? systemPalette.buttonText : undefined
    palette.inactive.buttonText: UserSettings.usesOwnPalette ? systemPalette.buttonText : undefined
    palette.highlight: UserSettings.usesOwnPalette ? systemPalette.highlight : undefined
    palette.highlightedText: UserSettings.usesOwnPalette ? systemPalette.highlightedText : undefined
    palette.placeholderText: UserSettings.usesOwnPalette ? systemPalette.placeholderText : undefined
    palette.light: UserSettings.usesOwnPalette ? systemPalette.light : undefined
    palette.midlight: UserSettings.usesOwnPalette ? systemPalette.midlight : undefined
    palette.mid: UserSettings.usesOwnPalette ? systemPalette.mid : undefined
    palette.dark: UserSettings.usesOwnPalette ? systemPalette.dark : undefined
    palette.shadow: UserSettings.usesOwnPalette ? systemPalette.shadow : undefined
    palette.disabled.windowText: UserSettings.usesOwnPalette ? systemPalette.placeholderText : undefined
    palette.disabled.text: UserSettings.usesOwnPalette ? systemPalette.placeholderText : undefined
    palette.disabled.buttonText: UserSettings.usesOwnPalette ? systemPalette.placeholderText : undefined

    title: {
        if (documentModel.displayName === "" && !documentModel.hasChanges)
            return Application.displayName;
        const name = documentModel.displayName === "" ? qsTr("Untitled") : documentModel.displayName;
        return qsTr("%1 – %2").arg(documentModel.hasChanges ? name + "*" : name).arg(Application.displayName);
    }
    onClosing: close => {
        if (benchmarkTriangles === 0 && !mayClose && (documentModel.hasChanges || isSaving)) {
            close.accepted = false;
            window.askThen(() => {
                mayClose = true;
                window.close();
            });
        }
    }

    // True once the user has answered the question about unsaved changes.
    property bool mayClose: false

    // What to do after saving, or null.
    property var afterSaving: null

    readonly property bool isSaving: documentModel.savingName !== ""
    readonly property bool hasOpenDialog: messageDialog.visible || changesDialog.visible || settingsDialog.visible || profileProblemDialog.visible || unitDialog.visible || saveNotesDialog.visible || addDialog.visible

    Component.onCompleted: {
        if (benchmarkTriangles > 0) {
            documentModel.addTestSphere(benchmarkTriangles);
            viewport.zoomToFit();
            benchmark.start(viewport);
        }
        if (initialFile.toString() !== "")
            documentModel.open(initialFile);
        OpenRequests.start();
    }

    Connections {
        target: OpenRequests

        function onRequested(file: url) {
            window.raise();
            window.requestActivate();
            if (!window.hasOpenDialog)
                window.openAfterAsking(file);
        }
    }

    // Calls `next`, which removes what is open. If that would lose changes, asks first.
    function askThen(next: var) {
        if (isSaving) {
            // Asks later if something was changed meanwhile.
            afterSaving = next;
        } else if (documentModel.hasChanges) {
            changesDialog.next = next;
            changesDialog.open();
        } else {
            next();
        }
    }

    function openAfterAsking(file: url) {
        askThen(() => documentModel.open(file));
    }

    // True if a single file is opened, not added to something.
    readonly property bool isEmpty: documentModel.objectCount === 0 && documentModel.loadingName === ""

    // Opens or adds files, as fits what is open. Asks if it can be either.
    function bring(files: list<url>, spot: point) {
        const known = files.filter(file => documentModel.canOpen(file));
        const project = files.find(file => documentModel.isProject(file));
        if (isEmpty && known.length === 1) {
            openWithOthers(known[0], files, spot);
        } else if (project || documentModel.objectCount > 0) {
            // With several models, none of them is the project.
            addDialog.first = project ?? (known.length === 1 ? known[0] : "");
            addDialog.files = Array.from(files);
            addDialog.spot = spot;
            addDialog.ask(fileNameOf(project ?? known[0] ?? files[0]), !!project, files.length);
        } else {
            documentModel.add(files, spot);
        }
    }

    // Opens one of the files, and then adds the others to it.
    function openWithOthers(file: url, files: list<url>, spot: point) {
        // Two urls are never the same object.
        const others = files.filter(other => other.toString() !== file.toString());
        askThen(() => {
            documentModel.open(file);
            if (others.length > 0)
                documentModel.add(others, spot);
        });
    }

    function fileNameOf(file: url): string {
        return decodeURIComponent(file.toString().split("/").pop());
    }

    function save() {
        if (documentModel.fileName === "")
            saveAs();
        else
            documentModel.save();
    }

    function saveAs() {
        if (documentModel.suggestedUrl.toString() !== "")
            saveDialog.selectedFile = documentModel.suggestedUrl;
        saveDialog.open();
    }

    function showMessage(title: string, message: string) {
        // Something else may have failed just before.
        messageDialog.message = messageDialog.visible ? messageDialog.message + "\n\n" + message : message;
        messageDialog.title = title;
        messageDialog.open();
    }

    DocumentModel {
        id: documentModel

        onOpened: notice => noticeBar.text = notice
        onUnitNeeded: (name, count) => unitDialog.ask(name, count, unitlessSize)
        onAdded: notice => {
            // Nothing else is there.
            if (selectedCount === objectCount)
                viewport.zoomToFit();
            if (notice !== "")
                noticeBar.text = notice;
        }
        onAddingFailed: message => window.showMessage(qsTr("Not every file was added"), message)
        onOpenFailed: message => window.showMessage(qsTr("The file wasn't opened"), message)
        onSaved: {
            const next = window.afterSaving;
            window.afterSaving = null;
            if (next)
                window.askThen(next);
        }
        onSaveFailed: message => {
            window.afterSaving = null;
            window.showMessage(qsTr("The file wasn't saved"), message);
        }
        onSaveQuestion: notes => saveNotesDialog.ask(notes)
        onNotSeparated: message => window.showMessage(qsTr("Nothing was separated"), message)
    }

    // Every shortcut comes from the table of actions.
    Instantiator {
        model: Controls.viewActions

        Shortcut {
            required property string modelData

            sequences: Controls.shortcuts[modelData]
            enabled: window.viewportAvailable && !window.hasOpenDialog && !transformBar.hasKeyboard && !solidToolBar.hasKeyboard && !objectPanel.hasKeyboard && (modelData !== "select.clear" || documentModel.selectedCount > 0 || viewport.picking !== 0)
            onActivated: viewport.trigger(modelData)
        }
    }

    FileDialog {
        id: openDialog

        nameFilters: documentModel.nameFilters
        fileMode: FileDialog.OpenFiles
        onAccepted: {
            if (selectedFiles.length === 1)
                window.openAfterAsking(selectedFiles[0]);
            else
                window.askThen(() => {
                    documentModel.clear();
                    window.bring(selectedFiles, viewport.spotAt(Qt.point(-1, -1)));
                });
        }
    }

    FileDialog {
        id: addFilesDialog

        title: qsTr("Add Files")
        nameFilters: documentModel.nameFilters
        fileMode: FileDialog.OpenFiles
        onAccepted: documentModel.add(selectedFiles, viewport.spotAt(Qt.point(-1, -1)))
    }

    FileDialog {
        id: saveDialog

        fileMode: FileDialog.SaveFile
        defaultSuffix: "3mf"
        nameFilters: [qsTr("3MF files (*.3mf)")]
        onAccepted: documentModel.saveAs(selectedFile)
        onRejected: window.afterSaving = null
    }

    Dialog {
        id: changesDialog

        property var next: null

        objectName: "changesDialog"
        anchors.centerIn: Overlay.overlay
        width: 460
        modal: true
        title: documentModel.canSave ? qsTr("Save your changes?") : qsTr("Discard your changes?")
        standardButtons: documentModel.canSave ? Dialog.Save | Dialog.Discard | Dialog.Cancel : Dialog.Discard | Dialog.Cancel
        onAccepted: {
            window.afterSaving = next;
            window.save();
        }
        onDiscarded: {
            const action = next;
            close();
            action();
        }

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: documentModel.canSave ? qsTr("Otherwise they are lost.") : qsTr("They are lost if you go on.")
        }
    }

    Dialog {
        id: messageDialog

        property string message

        objectName: "messageDialog"
        anchors.centerIn: Overlay.overlay
        width: 460
        modal: true
        standardButtons: Dialog.Ok

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: messageDialog.message
        }
    }

    SaveNotesDialog {
        id: saveNotesDialog

        objectName: "saveNotesDialog"
        onAccepted: documentModel.continueSaving(true)
        onRejected: {
            window.afterSaving = null;
            documentModel.continueSaving(false);
        }
    }

    UnitDialog {
        id: unitDialog

        objectName: "unitDialog"
        onChosen: millimeters => documentModel.chooseUnit(millimeters)
    }

    AddDialog {
        id: addDialog

        // What to open if something is opened, or empty for a new project with all files.
        property url first
        property list<url> files
        property point spot

        objectName: "addDialog"
        onOpenChosen: {
            if (first.toString() !== "")
                window.openWithOthers(first, files, spot);
            else
                window.askThen(() => {
                    documentModel.clear();
                    documentModel.add(files, spot);
                });
        }
        onAddChosen: documentModel.add(files, spot)
    }

    SettingsDialog {
        id: settingsDialog

        objectName: "settingsDialog"
    }

    ProfileProblemDialog {
        id: profileProblemDialog

        objectName: "profileProblemDialog"
        visible: UserSettings.problem !== ""
    }

    SolidTool {
        id: solidTool

        objectName: "solidTool"
        document: documentModel
    }

    ViewportBenchmark {
        id: benchmark
    }

    SystemPalette {
        id: systemPalette
    }

    Action {
        id: newAction

        text: qsTr("&New")
        shortcut: StandardKey.New
        enabled: !window.hasOpenDialog && !window.isSaving
        onTriggered: window.askThen(() => documentModel.clear())
    }

    Action {
        id: openAction

        text: qsTr("&Open…")
        shortcut: StandardKey.Open
        enabled: !window.hasOpenDialog && !window.isSaving
        onTriggered: openDialog.open()
    }

    Action {
        id: addFilesAction

        text: qsTr("A&dd Files…")
        enabled: openAction.enabled
        onTriggered: addFilesDialog.open()
    }

    Action {
        id: saveAction

        text: qsTr("&Save")
        shortcut: StandardKey.Save
        enabled: !window.hasOpenDialog && !window.isSaving && documentModel.objectCount > 0
        onTriggered: window.save()
    }

    Action {
        id: saveAsAction

        text: qsTr("Save &As…")
        // StandardKey.SaveAs has no key on Windows.
        shortcut: "Ctrl+Shift+S"
        enabled: saveAction.enabled
        onTriggered: window.saveAs()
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
        id: settingsAction

        text: qsTr("&Settings…")
        // StandardKey.Preferences has no key on Windows.
        shortcut: "Ctrl+,"
        enabled: !window.hasOpenDialog
        onTriggered: settingsDialog.open()
    }

    Action {
        id: zoomToFitAction

        text: qsTr("&Zoom to Fit")
        enabled: window.viewportAvailable
        onTriggered: viewport.zoomToFit()
    }

    ActionGroup {
        id: toolGroup
    }

    // The numbers are those of ArrangeTool in core/view/handles.h.
    Action {
        id: moveAction

        text: qsTr("&Move")
        checkable: true
        checked: viewport.arrangeTool === 0
        enabled: window.viewportAvailable
        ActionGroup.group: toolGroup
        onTriggered: viewport.trigger("arrange.move")
    }

    Action {
        id: rotateAction

        text: qsTr("&Rotate")
        checkable: true
        checked: viewport.arrangeTool === 1
        enabled: window.viewportAvailable
        ActionGroup.group: toolGroup
        onTriggered: viewport.trigger("arrange.rotate")
    }

    Action {
        id: scaleAction

        text: qsTr("S&cale")
        checkable: true
        checked: viewport.arrangeTool === 2
        enabled: window.viewportAvailable
        ActionGroup.group: toolGroup
        onTriggered: viewport.trigger("arrange.scale")
    }

    ActionGroup {
        id: styleGroup
    }

    // The numbers are those of ViewStyle in core/view/view_style.h.
    Action {
        id: shadedAction

        text: qsTr("S&haded")
        checkable: true
        checked: UserSettings.viewStyle === 0
        enabled: window.viewportAvailable
        ActionGroup.group: styleGroup
        onTriggered: viewport.trigger("view.shaded")
    }

    Action {
        id: edgesAction

        text: qsTr("Shaded with &Edges")
        checkable: true
        checked: UserSettings.viewStyle === 1
        enabled: window.viewportAvailable
        ActionGroup.group: styleGroup
        onTriggered: viewport.trigger("view.edges")
    }

    Action {
        id: wireframeAction

        text: qsTr("&Wireframe")
        checkable: true
        checked: UserSettings.viewStyle === 2
        enabled: window.viewportAvailable
        ActionGroup.group: styleGroup
        onTriggered: viewport.trigger("view.wireframe")
    }

    Action {
        id: xrayAction

        text: qsTr("&X-Ray")
        checkable: true
        checked: UserSettings.viewStyle === 3
        enabled: window.viewportAvailable
        ActionGroup.group: styleGroup
        onTriggered: viewport.trigger("view.xray")
    }

    Action {
        id: orthographicAction

        text: qsTr("Orthogra&phic")
        checkable: true
        checked: UserSettings.orthographic
        enabled: window.viewportAvailable
        onTriggered: UserSettings.orthographic = checked
    }

    Action {
        id: showFaultsAction

        text: qsTr("Show F&aults")
        checkable: true
        checked: UserSettings.showFaults
        onTriggered: UserSettings.showFaults = checked
    }

    Action {
        id: showLogAction

        text: qsTr("Show &Log File")
        enabled: AppLog.file.toString() !== ""
        onTriggered: Qt.openUrlExternally(AppLog.file)
    }

    Action {
        id: quitAction

        text: qsTr("&Quit")
        shortcut: StandardKey.Quit
        onTriggered: window.close()
    }

    component ViewItem: MenuItem {
        required property string actionId
        required property Viewport view
        // How many objects must be selected.
        property int selectionNeeded: 0

        enabled: view.visible && view.document.selectedCount >= selectionNeeded
        onTriggered: view.trigger(actionId)
    }

    component CombineMenu: Menu {
        title: qsTr("&Combine")

        ViewItem {
            text: qsTr("&Merge")
            actionId: "edit.merge"
            view: viewport
            selectionNeeded: 2
        }
        ViewItem {
            text: qsTr("&Subtract")
            actionId: "edit.subtract"
            view: viewport
            selectionNeeded: 2
        }
        ViewItem {
            text: qsTr("&Intersect")
            actionId: "edit.intersect"
            view: viewport
            selectionNeeded: 2
        }
        MenuSeparator {}
        ViewItem {
            text: qsTr("S&plit…")
            actionId: "edit.split"
            view: viewport
            selectionNeeded: 1
        }
    }

    component InsertMenu: Menu {
        title: qsTr("&Insert")

        ViewItem {
            text: qsTr("&Box")
            actionId: "insert.box"
            view: viewport
        }
        ViewItem {
            text: qsTr("&Cylinder")
            actionId: "insert.cylinder"
            view: viewport
        }
        ViewItem {
            text: qsTr("C&one")
            actionId: "insert.cone"
            view: viewport
        }
        ViewItem {
            text: qsTr("&Pyramid")
            actionId: "insert.pyramid"
            view: viewport
        }
        ViewItem {
            text: qsTr("&Sphere")
            actionId: "insert.sphere"
            view: viewport
        }
        ViewItem {
            text: qsTr("&Wedge")
            actionId: "insert.wedge"
            view: viewport
        }
        ViewItem {
            text: qsTr("&Hexagonal Prism")
            actionId: "insert.hexagonal_prism"
            view: viewport
        }
        ViewItem {
            text: qsTr("T&etrahedron")
            actionId: "insert.tetrahedron"
            view: viewport
        }
        ViewItem {
            text: qsTr("&Torus")
            actionId: "insert.torus"
            view: viewport
        }
        ViewItem {
            text: qsTr("T&ube")
            actionId: "insert.tube"
            view: viewport
        }
    }

    menuBar: MenuBar {
        Menu {
            title: qsTr("&File")

            MenuItem {
                action: newAction
            }
            MenuItem {
                action: openAction
            }
            MenuItem {
                action: addFilesAction
            }
            MenuSeparator {}
            MenuItem {
                action: saveAction
            }
            MenuItem {
                action: saveAsAction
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
                text: qsTr("Cu&t")
                actionId: "edit.cut"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("&Copy")
                actionId: "edit.copy"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("&Paste")
                actionId: "edit.paste"
                view: viewport
                enabled: view.visible && documentModel.canPaste
            }
            ViewItem {
                text: qsTr("&Duplicate")
                actionId: "edit.duplicate"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("D&elete")
                actionId: "edit.delete"
                view: viewport
                selectionNeeded: 1
            }
            MenuSeparator {}
            ViewItem {
                text: qsTr("Select &All")
                actionId: "select.all"
                view: viewport
            }
            ViewItem {
                text: qsTr("Clear Selectio&n")
                actionId: "select.clear"
                view: viewport
            }
            MenuSeparator {}
            MenuItem {
                action: settingsAction
            }
        }

        InsertMenu {}
        CombineMenu {}

        Menu {
            title: qsTr("&Object")

            MenuItem {
                action: moveAction
            }
            MenuItem {
                action: rotateAction
            }
            MenuItem {
                action: scaleAction
            }
            MenuSeparator {}
            ViewItem {
                text: qsTr("&Settle on the Plate")
                actionId: "arrange.settle"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("&Lay Face on the Plate")
                actionId: "arrange.lay_face"
                view: viewport
                enabled: view.visible && documentModel.objectCount > 0
            }
            MenuSeparator {}
            ViewItem {
                text: qsTr("&Group")
                actionId: "edit.group"
                view: viewport
                selectionNeeded: 2
            }
            ViewItem {
                text: qsTr("&Ungroup")
                actionId: "edit.ungroup"
                view: viewport
                enabled: view.visible && documentModel.canUngroup
            }
            ViewItem {
                text: qsTr("Se&parate the Pieces")
                actionId: "edit.separate"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("Re&name…")
                actionId: "edit.rename"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("Loc&k")
                actionId: "edit.lock"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("Unl&ock All")
                actionId: "edit.unlock_all"
                view: viewport
                enabled: view.visible && documentModel.hasLocked
            }
            MenuSeparator {}
            MenuItem {
                objectName: "objectAxesItem"
                text: qsTr("Use the Object's &Axes")
                checkable: true
                checked: documentModel.usesObjectAxes
                onTriggered: documentModel.usesObjectAxes = checked
            }
            MenuSeparator {}
            ViewItem {
                text: qsTr("Mirror Left to Right (&X)")
                actionId: "arrange.mirror_x"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("Mirror Front to Back (&Y)")
                actionId: "arrange.mirror_y"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("Mirror Top to Bottom (&Z)")
                actionId: "arrange.mirror_z"
                view: viewport
                selectionNeeded: 1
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
            MenuItem {
                objectName: "isolateItem"
                text: qsTr("Show Only the Selectio&n")
                checkable: true
                checked: documentModel.isIsolated
                enabled: window.viewportAvailable && (documentModel.isIsolated || documentModel.selectedCount > 0)
                onTriggered: viewport.trigger("view.isolate")
            }
            ViewItem {
                text: qsTr("Hi&de")
                actionId: "view.hide"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("Show &Everything")
                actionId: "view.show_all"
                view: viewport
                enabled: view.visible && (documentModel.hasHidden || documentModel.isIsolated)
            }
            MenuSeparator {}
            MenuItem {
                action: shadedAction
            }
            MenuItem {
                action: edgesAction
            }
            MenuItem {
                action: wireframeAction
            }
            MenuItem {
                action: xrayAction
            }
            MenuSeparator {}
            MenuItem {
                action: orthographicAction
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

        Menu {
            title: qsTr("&Help")

            MenuItem {
                action: showLogAction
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
                objectName: "saveButton"
                action: saveAction
            }
            ToolButton {
                objectName: "insertButton"
                text: qsTr("Insert")
                enabled: window.viewportAvailable
                down: pressed || insertMenu.visible
                onClicked: insertMenu.popup(this, 0, height)

                InsertMenu {
                    id: insertMenu

                    objectName: "insertMenu"
                }
            }
            ToolButton {
                objectName: "combineButton"
                text: qsTr("Combine")
                enabled: window.viewportAvailable && documentModel.selectedCount > 0
                down: pressed || combineMenu.visible
                onClicked: combineMenu.popup(this, 0, height)

                CombineMenu {
                    id: combineMenu

                    objectName: "combineMenu"
                }
            }
            ToolSeparator {}
            ToolButton {
                objectName: "moveButton"
                action: moveAction
            }
            ToolButton {
                objectName: "rotateButton"
                action: rotateAction
            }
            ToolButton {
                objectName: "scaleButton"
                action: scaleAction
            }
            ToolSeparator {}
            ToolButton {
                action: zoomToFitAction
            }
            ToolButton {
                objectName: "viewStyleButton"
                text: qsTr("View Style")
                enabled: window.viewportAvailable
                down: pressed || styleMenu.visible
                onClicked: styleMenu.popup(this, 0, height)

                Menu {
                    id: styleMenu

                    objectName: "styleMenu"

                    MenuItem {
                        action: shadedAction
                    }
                    MenuItem {
                        action: edgesAction
                    }
                    MenuItem {
                        action: wireframeAction
                    }
                    MenuItem {
                        action: xrayAction
                    }
                    MenuSeparator {}
                    MenuItem {
                        action: orthographicAction
                    }
                }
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
                objectName: "statusText"
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: {
                    if (benchmark.report !== "")
                        return benchmark.report;
                    if (window.benchmarkTriangles > 0)
                        return qsTr("Measuring…");
                    if (window.isSaving)
                        return qsTr("Saving %1…").arg(documentModel.savingName);
                    const plate = [documentModel.plateSize.width, documentModel.plateSize.height].map(size => (size / UserSettings.unitMillimeters).toLocaleString(Qt.locale(), "g", 6));
                    return qsTr("Objects: %1 · Triangles: %2 · Plate: %3 × %4 %5").arg(documentModel.objectCount.toLocaleString(Qt.locale(), "f", 0)).arg(documentModel.triangleCount.toLocaleString(Qt.locale(), "f", 0)).arg(plate[0]).arg(plate[1]).arg(UserSettings.unitName);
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
        solidTool: solidTool
        onRenameRequested: objectPanel.rename()
        showFaults: UserSettings.showFaults
        selectionColor: systemPalette.highlight
        cutterColor: "#c000c0"
        edgeColor: Qt.alpha(systemPalette.windowText, 0.6)
        holeColor: "#e00000"
        crowdedEdgeColor: "#c000c0"
        crossingColor: "#00a8a8"
        backgroundColor: systemPalette.window
        gridColor: Qt.alpha(systemPalette.windowText, 0.35)
        objectColor: "#e08a3c"
        xAxisColor: "#d32f2f"
        yAxisColor: "#2e8b30"
        zAxisColor: "#2f6fd8"
        activeHandleColor: systemPalette.windowText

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

    TransformBar {
        id: transformBar

        objectName: "transformBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && documentModel.selectedCount > 0 && solidTool.mode < 0
        view: viewport
    }

    SolidToolBar {
        id: solidToolBar

        objectName: "solidToolBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && solidTool.mode >= 0
        tool: solidTool
        onEscaped: viewport.forceActiveFocus()
    }

    Pane {
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: transformBar.visible ? transformBar.top : solidToolBar.visible ? solidToolBar.top : viewport.bottom
        anchors.bottomMargin: 8
        visible: dragLabel.text !== ""

        Label {
            id: dragLabel

            objectName: "dragLabel"
            font.pixelSize: 20
            text: viewport.picking === 1 ? qsTr("Click the face to lay on the plate") : viewport.picking === 2 ? qsTr("Click the point to turn and scale around") : viewport.dragText
        }
    }

    ObjectPanel {
        id: objectPanel

        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 280
        document: documentModel
        onEscaped: viewport.forceActiveFocus()
        onFaultChosen: row => viewport.zoomToFault(faults, row)
    }

    ColumnLayout {
        anchors.centerIn: viewport
        visible: window.viewportAvailable && documentModel.objectCount === 0 && documentModel.loadingName === ""
        spacing: 12

        Label {
            Layout.alignment: Qt.AlignHCenter
            font.pixelSize: 20
            text: qsTr("Drop a 3D model here")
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
        property string settingsText: UserSettings.notice

        objectName: "noticeBar"
        anchors.left: viewport.left
        anchors.right: viewport.right
        anchors.top: parent.top
        visible: text !== "" || settingsText !== ""

        Connections {
            target: UserSettings

            function onStateChanged() {
                noticeBar.settingsText = UserSettings.notice;
            }
        }

        RowLayout {
            anchors.fill: parent

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: [noticeBar.text, noticeBar.settingsText].filter(text => text !== "").join("\n")
            }
            Button {
                text: qsTr("Close")
                onClicked: {
                    noticeBar.text = "";
                    noticeBar.settingsText = "";
                }
            }
        }
    }

    DropArea {
        id: dropArea

        // Those that are dragged over the window and can be opened.
        property list<url> files

        property int unknownCount: 0
        property bool hasProject: false
        // Where they would go.
        property point spot

        // What dropping will do.
        readonly property string description: {
            if (files.length === 0)
                return qsTr("Mulciber can't open this kind of file");
            const name = window.fileNameOf(files[0]);
            const what = files.length > 1 ? qsTr("%1 files").arg(files.length) : qsTr("“%1”").arg(name);
            let text = "";
            if (window.isEmpty && files.length === 1)
                text = qsTr("Open “%1”").arg(name);
            else if (hasProject)
                text = files.length > 1 ? qsTr("Open a project, or add %1").arg(what) : qsTr("Open “%1”, or add its objects").arg(name);
            else {
                const plate = documentModel.plateCount > 1 ? qsTr("plate %1").arg(documentModel.plateNear(spot)) : qsTr("the plate");
                text = documentModel.objectCount > 0 ? qsTr("Make a new project with %1, or add to %2").arg(what).arg(plate) : qsTr("Add %1 to %2").arg(what).arg(plate);
            }
            return unknownCount > 0 ? qsTr("%1\nFiles of another kind, which can't be opened: %2").arg(text).arg(unknownCount) : text;
        }

        function offer(urls: list<url>) {
            files = urls.filter(url => documentModel.canOpen(url));
            unknownCount = urls.length - files.length;
            hasProject = files.some(url => documentModel.isProject(url));
        }

        function pointAt(x: real, y: real) {
            spot = viewport.spotAt(viewport.mapFromItem(dropArea, x, y));
        }

        // Some systems tell only now what was dragged.
        function finish(urls: list<url>): bool {
            offer(urls);
            if (files.length > 0)
                window.bring(urls, spot);
            else
                window.showMessage(qsTr("The file wasn't opened"), description + ".");
            return files.length > 0;
        }

        objectName: "dropArea"
        anchors.fill: parent
        enabled: !window.hasOpenDialog && !window.isSaving
        onEntered: drag => {
            offer(drag.urls);
            pointAt(drag.x, drag.y);
        }
        onPositionChanged: drag => pointAt(drag.x, drag.y)
        onDropped: drop => {
            pointAt(drop.x, drop.y);
            if (finish(drop.urls))
                drop.accept();
        }

        Rectangle {
            anchors.fill: parent
            visible: dropArea.containsDrag
            color: Qt.alpha(systemPalette.highlight, 0.25)
            border.color: systemPalette.highlight
            border.width: 3

            Label {
                anchors.centerIn: parent
                width: parent.width - 48
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                font.pixelSize: 20
                text: dropArea.description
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

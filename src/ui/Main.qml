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
    // Added to it.
    property list<url> otherFiles
    // Only the first window asks about unsaved work that a crash left.
    property bool offersRecovery: true

    // Read by Windows to find the window of a file.
    readonly property DocumentModel document: documentModel
    // Not a setting, so it begins anew in each window.
    property bool showsObjectList: true
    readonly property bool isDark: systemPalette.window.hslLightness < 0.5
    readonly property bool isCurrent: Windows.current === window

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
        } else {
            Windows.leave(window);
        }
    }

    // True once the user has answered the question about unsaved changes.
    property bool mayClose: false

    // What to do after saving, or null.
    property var afterSaving: null

    // The user, or an error, keeps the document open.
    function dropClosing() {
        afterSaving = null;
        Windows.stay();
    }

    readonly property bool isSaving: documentModel.savingName !== ""
    readonly property bool hasOpenDialog: messageDialog.visible || slicerProblemDialog.visible || changesDialog.visible || settingsDialog.visible || profileProblemDialog.visible || unitDialog.visible || saveNotesDialog.visible || addDialog.visible || manyFilesDialog.visible || recoverDialog.visible || conflictDialog.visible || replaceDialog.visible || slicerDialog.visible || profileDialog.visible || aboutDialog.visible || updateNotesDialog.visible || pluginDialog.visible || plateDialog.visible || repairScriptsDialog.visible || groundDialog.visible || meshEnterDialog.visible || meshLeaveDialog.visible || meshExtractDialog.visible || meshSaveDialog.visible || colorBar.hasOpenDialog

    Component.onCompleted: {
        if (benchmarkTriangles > 0) {
            documentModel.addTestSphere(benchmarkTriangles);
            viewport.zoomToFit();
            benchmark.start(viewport);
        }
        Windows.join(window);
        if (initialFile.toString() !== "")
            documentModel.open(initialFile);
        if (otherFiles.length > 0)
            documentModel.add(otherFiles, viewport.spotAt(Qt.point(-1, -1)));
        OpenRequests.start();
        if (benchmarkTriangles === 0 && offersRecovery)
            recoverDialog.ask(documentModel.findRecoverable());
    }

    Connections {
        target: OpenRequests

        function onRequested(file: url) {
            if (window.isCurrent)
                window.openHereOrElsewhere(file);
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

    function restartToUpdate() {
        Windows.closeOthers(window, () => askThen(() => {
                if (Updates.restart(documentModel.fileUrl)) {
                    mayClose = true;
                    window.close();
                }
            }));
    }

    // Goes to the window that has the file already. Otherwise opens it here if nothing is open, and
    // in a new window if something is.
    function openHereOrElsewhere(file: url) {
        if (Windows.show(file))
            return;
        if (isEmpty && !hasOpenDialog && !isSaving) {
            window.raise();
            window.requestActivate();
            documentModel.open(file);
        } else {
            Windows.open(file);
        }
    }

    function openAfterAsking(file: url) {
        // If it is open here, the user gets it again as it was.
        if (!Windows.show(file, window))
            askThen(() => documentModel.open(file));
    }

    // True if a single file is opened, not added to something.
    readonly property bool isEmpty: documentModel.objectCount === 0 && documentModel.loadingName === ""

    // Opens or adds files, as fits what is open. Asks if it can be either. Of folders, takes what is
    // directly inside.
    function bring(urls: list<url>, spot: point) {
        const files = documentModel.withoutFolders(urls);
        const fromFolders = files.length - urls.filter(url => !documentModel.isFolder(url)).length;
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
        } else if (fromFolders > 20) {
            manyFilesDialog.ask(files, files.length, spot);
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

    function recoverElsewhere(id: string) {
        const other = Windows.open() as Main;
        other.recoverFrom(documentModel, id);
    }

    function recoverFrom(model: DocumentModel, id: string) {
        documentModel.recoverFrom(model, id);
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

    function chooseExport(selectionOnly: bool) {
        exportDialog.selectionOnly = selectionOnly;
        const suggested = exporter.suggestedUrl(selectionOnly);
        if (suggested.toString() !== "")
            exportDialog.selectedFile = suggested;
        exportDialog.selectedNameFilter.index = exporter.lastFilter();
        exportDialog.open();
    }

    function openInSlicer() {
        // It may have been installed or removed since.
        Slicer.refresh();
        if (Slicer.problem !== "")
            slicerProblemDialog.show(Slicer.problem);
        else if (Slicer.file !== Slicer.Project)
            exporter.exportForSlicer(Slicer.file === Slicer.Stl);
        else if (documentModel.hasChanges || documentModel.fileName === "")
            // The slicer reads the file, so that has to be up to date.
            slicerDialog.open();
        else
            startSlicer(documentModel.fileUrl, "");
    }

    // `notice` says what the file doesn't have.
    function startSlicer(file: url, notice: string) {
        if (!Slicer.open(file))
            slicerProblemDialog.show(qsTr("The system can't start the program of this command line: %1").arg(Slicer.commandLine));
        else if (Slicer.file !== Slicer.Project)
            noticeBar.text = [qsTr("The model was sent to %1.").arg(Slicer.name), notice].join(" ").trim();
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
            window.dropClosing();
            window.showMessage(qsTr("The file wasn't saved"), message);
        }
        onSaveConflict: conflictDialog.ask(true)
        onRecoveryFailed: noticeBar.text = qsTr("Mulciber can't keep a copy of your unsaved work in case it stops. Is the disk full? Save often.")
        onSaveQuestion: notes => saveNotesDialog.ask(notes)
        onArranged: (notice, hasNewPlates) => {
            if (notice !== "")
                noticeBar.text = notice;
            if (hasNewPlates)
                viewport.zoomToFit();
        }
        onNotSeparated: message => window.showMessage(qsTr("Nothing was separated"), message)
    }

    Exporter {
        id: exporter

        objectName: "exporter"
        document: documentModel
        onReplaceQuestion: name => {
            replaceDialog.name = name;
            replaceDialog.open();
        }
        onExported: notice => noticeBar.text = notice
        onExportedForSlicer: (file, notice) => window.startSlicer(file, notice)
        onFailed: message => window.showMessage(qsTr("Nothing was exported"), message)
    }

    // Not while something else is asked or done.
    readonly property bool isFileOutdated: documentModel.wasChangedOutside && !hasOpenDialog && !isSaving && documentModel.loadingName === ""
    onIsFileOutdatedChanged: {
        Qt.callLater(askAboutFile);
    }
    function askAboutFile() {
        if (isFileOutdated)
            conflictDialog.ask(false);
    }

    // While a mesh is edited, some keys mean something else.
    readonly property var shortcuts: meshEditTool.isActive ? Controls.meshShortcuts : colorTool.isActive && colorTool.target === ColorTool.Brush ? brushShortcuts : Controls.shortcuts
    // The keys for the size of the brush mean nothing else while it is used.
    readonly property var brushShortcuts: {
        const ids = ["mesh.brush_bigger", "mesh.brush_smaller"];
        const taken = ids.reduce((keys, id) => keys.concat(Controls.meshShortcuts[id] ?? []), []);
        const result = {};
        for (const id in Controls.shortcuts)
            result[id] = Controls.shortcuts[id].filter(key => !taken.includes(key));
        ids.forEach(id => result[id] = Controls.meshShortcuts[id] ?? []);
        return result;
    }

    // Nothing else has the keyboard.
    readonly property bool viewHasKeys: window.viewportAvailable && !window.hasOpenDialog && !transformBar.hasKeyboard && !solidToolBar.hasKeyboard && !objectPanel.hasKeyboard && !sectionBar.hasKeyboard && !placeBar.hasKeyboard && !screwBar.hasKeyboard && !faceBar.hasKeyboard && !colorBar.hasKeyboard && !faceSelectBar.hasKeyboard && !meshToolBar.hasKeyboard && !meshChangeBar.hasKeyboard && !hollowBar.hasKeyboard && !simplifyBar.hasKeyboard && !pluginToolBar.hasKeyboard && !smoothBar.hasKeyboard && !offsetBar.hasKeyboard && !edgeBar.hasKeyboard && !threadBar.hasKeyboard && !thickenBar.hasKeyboard && !extrudeBar.hasKeyboard && !copiesBar.hasKeyboard && !workPlaneBar.hasKeyboard && !outlineBar.hasKeyboard && !fitBar.hasKeyboard && !overhangBar.hasKeyboard && !thinWallBar.hasKeyboard && !measureBar.hasKeyboard && !repairBar.hasKeyboard

    // Every shortcut comes from the table of actions.
    Instantiator {
        model: Controls.viewActions

        Shortcut {
            required property string modelData

            sequences: window.shortcuts[modelData]
            enabled: window.viewHasKeys && (modelData !== "select.clear" || documentModel.selectedCount > 0 || viewport.picking !== 0 || measureTool.isActive || placeTool.isActive || screwTool.isActive || faceTool.isActive || edgeTool.isActive || threadTool.isActive || colorTool.isActive || faceSelectTool.isActive || meshEditTool.isActive || hollowTool.isActive || simplifyTool.isActive || pluginTool.isActive || copyTool.isActive || workPlaneTool.isActive || textTool.isActive || outlineTool.isActive || repairTool.state !== 0)
            onActivated: viewport.trigger(modelData)
        }
    }

    Instantiator {
        model: Plugins.tools

        Shortcut {
            required property var modelData

            sequences: window.shortcuts[modelData.actionId] ?? []
            enabled: window.viewHasKeys
            onActivated: viewport.trigger(modelData.actionId)
        }
    }

    // What the window does itself. The first shortcut of each belongs to its Action, so that the menu
    // bar of macOS can show it.
    readonly property var windowActions: ({
            "file.new": newAction,
            "file.new_window": newWindowAction,
            "file.open_in_new_window": openInNewWindowAction,
            "file.close_window": closeWindowAction,
            "file.open": openAction,
            "file.open_again": openAgainAction,
            "file.add": addFilesAction,
            "file.save": saveAction,
            "file.save_as": saveAsAction,
            "file.export": exportAction,
            "file.export_selection": exportSelectionAction,
            "file.open_in_slicer": slicerAction,
            "file.quit": quitAction,
            "edit.undo": undoAction,
            "edit.redo": redoAction,
            "edit.settings": settingsAction,
            "edit.controls": customizeAction,
            "edit.plugins": pluginsAction,
            "help.check_for_updates": checkForUpdatesAction,
            "help.show_log": showLogAction,
            "help.about": aboutAction,
            "view.show_cube": showCubeAction,
            "view.dark_for_now": darkForNowAction,
            "view.show_object_list": showObjectListAction,
            "view.show_faults": showFaultsAction,
            "view.show_tool_names": showToolNamesAction,
            "view.show_tooltips": showTooltipsAction,
            "view.ground_settings": groundSettingsAction,
            "arrange.plate_settings": plateSettingsAction,
            "edit.repair_scripts": repairScriptsAction
        })

    Instantiator {
        model: Controls.windowActions

        Shortcut {
            required property string modelData

            readonly property Action target: window.windowActions[modelData]

            sequences: window.shortcuts[modelData].slice(1)
            enabled: target.enabled
            onActivated: target.trigger()
        }
    }

    function firstShortcut(id: string): string {
        return shortcuts[id][0] ?? "";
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
        id: newWindowDialog

        title: qsTr("Open in a New Window")
        nameFilters: documentModel.nameFilters
        fileMode: FileDialog.OpenFiles
        onAccepted: window.openInNewWindows(selectedFiles)
    }

    // One for each.
    function openInNewWindows(files: list<url>) {
        for (const file of files) {
            if (!Windows.show(file))
                Windows.open(file);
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
        onRejected: window.dropClosing()
    }

    FileDialog {
        id: exportDialog

        property bool selectionOnly: false

        title: selectionOnly ? qsTr("Export the selection") : qsTr("Export everything")
        fileMode: FileDialog.SaveFile
        nameFilters: exporter.nameFilters
        defaultSuffix: selectedNameFilter.extensions[0] ?? ""
        onAccepted: exporter.exportTo(selectedFile, selectionOnly)
    }

    Dialog {
        id: replaceDialog

        property string name

        objectName: "replaceDialog"
        anchors.centerIn: Overlay.overlay
        width: 460
        modal: true
        title: qsTr("Replace “%1” too?").arg(name)
        onAccepted: exporter.continueExport(true)
        onRejected: exporter.continueExport(false)

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: qsTr("The colors go in this second file, which exists already.")
        }

        footer: DialogButtonBox {
            PushButton {
                text: qsTr("Replace")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            PushButton {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
    }

    Dialog {
        id: slicerDialog

        objectName: "slicerDialog"
        anchors.centerIn: Overlay.overlay
        width: 460
        modal: true
        title: qsTr("Save first?")
        onAccepted: {
            window.afterSaving = () => window.openInSlicer();
            window.save();
        }

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: qsTr("%1 opens the saved file, so it wouldn't have your latest changes.").arg(Slicer.name)
        }

        footer: DialogButtonBox {
            PushButton {
                text: qsTr("Save and Open")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            PushButton {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
    }

    Dialog {
        id: slicerProblemDialog

        property string message

        function show(problem: string) {
            message = problem;
            title = qsTr("%1 wasn't started").arg(Slicer.name);
            open();
        }

        objectName: "slicerProblemDialog"
        anchors.centerIn: Overlay.overlay
        width: 460
        modal: true
        onAccepted: settingsDialog.openSlicer()

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: slicerProblemDialog.message
        }

        footer: DialogButtonBox {
            PushButton {
                text: qsTr("Slicer Settings…")
                tip: qsTr("Shows which slicer is used and how it is started.")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
            PushButton {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
        }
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
        onRejected: Windows.stay()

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
            window.dropClosing();
            documentModel.continueSaving(false);
        }
    }

    UnitDialog {
        id: unitDialog

        objectName: "unitDialog"
        onChosen: millimeters => documentModel.chooseUnit(millimeters)
        onChosenAgain: (file, millimeters, up) => window.askThen(() => documentModel.openAgain(file, millimeters, up))
    }

    ManyFilesDialog {
        id: manyFilesDialog

        objectName: "manyFilesDialog"
        onAccepted: documentModel.add(files, spot)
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
        onWindowChosen: {
            // Two urls are never the same object.
            const others = files.filter(other => other.toString() !== first.toString());
            if (first.toString() === "" || !Windows.show(first))
                Windows.open(first, others);
        }
    }

    RecoverDialog {
        id: recoverDialog

        objectName: "recoverDialog"
        onRecoverChosen: id => {
            if (window.isEmpty)
                documentModel.recover(id);
            else
                window.recoverElsewhere(id);
        }
        onDeleteChosen: id => documentModel.deleteRecoverable(id)
        onClosed: documentModel.leaveRecoverable()
    }

    FileConflictDialog {
        id: conflictDialog

        objectName: "conflictDialog"
        name: documentModel.fileName
        hasChanges: documentModel.hasChanges
        // The user knows about this change now. After another one, this asks again.
        onAboutToShow: documentModel.keepVersion()
        onReloadChosen: documentModel.open(documentModel.fileUrl)
        onReplaceChosen: documentModel.replaceFile()
        onSaveAsChosen: window.saveAs()
        onRejected: window.dropClosing()
    }

    SettingsDialog {
        id: settingsDialog

        objectName: "settingsDialog"
        profileDialog: profileDialog
        pluginDialog: pluginDialog
    }

    PlateDialog {
        id: plateDialog

        objectName: "plateDialog"
        document: documentModel
    }

    RepairScriptsDialog {
        id: repairScriptsDialog

        objectName: "repairScriptsDialog"
        document: documentModel
        onScriptChosen: (scripts, memory) => viewport.repairWith(scripts, memory)
    }

    GroundDialog {
        id: groundDialog

        objectName: "groundDialog"
        document: documentModel
        onPlacingChosen: {
            groundDialog.close();
            viewport.trigger("view.place_origin");
        }
    }

    PluginDialog {
        id: pluginDialog

        objectName: "pluginDialog"
        isCurrent: window.isCurrent
        onFailed: message => window.showMessage(qsTr("Plugins"), message)
        onInstalled: name => noticeBar.text = qsTr("“%1” is installed.").arg(name)
        onTurnedOff: name => window.showMessage(qsTr("A plugin was turned off"), qsTr("“%1” crashed three times in a row, so it isn't used any more. You can turn it on again in Settings, Plugins.").arg(name))
    }

    ProfileDialog {
        id: profileDialog

        objectName: "profileDialog"
        onFailed: message => window.showMessage(qsTr("Settings"), message)
    }

    AboutDialog {
        id: aboutDialog

        objectName: "aboutDialog"
    }

    UpdateNotesDialog {
        id: updateNotesDialog

        objectName: "updateNotesDialog"
    }

    ProfileProblemDialog {
        id: profileProblemDialog

        objectName: "profileProblemDialog"
        visible: UserSettings.problem !== "" && window.isCurrent
    }

    SolidTool {
        id: solidTool

        objectName: "solidTool"
        document: documentModel
    }

    SectionView {
        id: sectionView

        objectName: "sectionView"
        document: documentModel
    }

    MeasureTool {
        id: measureTool

        objectName: "measureTool"
        document: documentModel
    }

    PlaceTool {
        id: placeTool

        objectName: "placeTool"
        document: documentModel
    }

    CopyTool {
        id: copyTool

        objectName: "copyTool"
        document: documentModel
    }

    TextTool {
        id: textTool

        objectName: "textTool"
        document: documentModel
    }

    OutlineTool {
        id: outlineTool

        objectName: "outlineTool"
        document: documentModel
    }

    WorkPlaneTool {
        id: workPlaneTool

        objectName: "workPlaneTool"
        document: documentModel
    }

    FitTool {
        id: fitTool

        objectName: "fitTool"
        document: documentModel
    }

    BalanceTool {
        id: balanceTool

        objectName: "balanceTool"
        document: documentModel
    }

    ThinWallTool {
        id: thinWallTool

        objectName: "thinWallTool"
        document: documentModel
    }

    OverhangTool {
        id: overhangTool

        objectName: "overhangTool"
        document: documentModel
    }

    FaceTool {
        id: faceTool

        objectName: "faceTool"
        document: documentModel
    }

    ColorTool {
        id: colorTool

        objectName: "colorTool"
        document: documentModel
    }

    FaceSelectTool {
        id: faceSelectTool

        objectName: "faceSelectTool"
        document: documentModel
    }

    MeshEditTool {
        id: meshEditTool

        objectName: "meshEditTool"
        document: documentModel
        onAsked: meshEnterDialog.open()
        onBrokenFound: meshLeaveDialog.open()
        onExtractAsked: meshExtractDialog.open()
        onSaveAsked: meshSaveDialog.open()
    }

    MeshChangeTool {
        id: meshChangeTool

        objectName: "meshChangeTool"
        edit: meshEditTool
    }

    MeshFaultModel {
        id: meshFaultModel

        objectName: "meshFaultModel"
        tool: meshEditTool
    }

    MeshExtractDialog {
        id: meshExtractDialog

        objectName: "meshExtractDialog"
        tool: meshEditTool
    }

    MeshSaveDialog {
        id: meshSaveDialog

        objectName: "meshSaveDialog"
        tool: meshEditTool
    }

    MeshEnterDialog {
        id: meshEnterDialog

        objectName: "meshEnterDialog"
        tool: meshEditTool
    }

    MeshLeaveDialog {
        id: meshLeaveDialog

        objectName: "meshLeaveDialog"
        tool: meshEditTool
        onRepairChosen: viewport.trigger("edit.repair")
    }

    HollowTool {
        id: hollowTool

        objectName: "hollowTool"
        document: documentModel
    }

    PluginTool {
        id: pluginTool

        objectName: "pluginTool"
        document: documentModel
    }

    SimplifyTool {
        id: simplifyTool

        objectName: "simplifyTool"
        document: documentModel
    }

    SmoothTool {
        id: smoothTool

        objectName: "smoothTool"
        document: documentModel
    }

    ThreadTool {
        id: threadTool

        objectName: "threadTool"
        document: documentModel
    }

    EdgeTool {
        id: edgeTool

        objectName: "edgeTool"
        document: documentModel
    }

    OffsetTool {
        id: offsetTool

        objectName: "offsetTool"
        document: documentModel
    }

    ThickenTool {
        id: thickenTool

        objectName: "thickenTool"
        document: documentModel
    }

    ExtrudeTool {
        id: extrudeTool

        objectName: "extrudeTool"
        document: documentModel
    }

    ScrewTool {
        id: screwTool

        objectName: "screwTool"
        document: documentModel
    }

    RepairTool {
        id: repairTool

        objectName: "repairTool"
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
        shortcut: window.firstShortcut("file.new")
        enabled: !window.hasOpenDialog && !window.isSaving
        onTriggered: window.askThen(() => documentModel.clear())
    }

    Action {
        id: newWindowAction

        text: qsTr("New &Window")
        shortcut: window.firstShortcut("file.new_window")
        onTriggered: Windows.open()
    }

    Action {
        id: openInNewWindowAction

        text: qsTr("Open in New W&indow…")
        shortcut: window.firstShortcut("file.open_in_new_window")
        enabled: !window.hasOpenDialog
        onTriggered: newWindowDialog.open()
    }

    Action {
        id: closeWindowAction

        text: qsTr("&Close Window")
        shortcut: window.firstShortcut("file.close_window")
        onTriggered: window.close()
    }

    Action {
        id: openAction

        text: qsTr("&Open…")
        shortcut: window.firstShortcut("file.open")
        enabled: !window.hasOpenDialog && !window.isSaving
        onTriggered: openDialog.open()
    }

    Action {
        id: openAgainAction

        text: qsTr("Open Again With Another &Unit or Direction…")
        shortcut: window.firstShortcut("file.open_again")
        enabled: openAction.enabled && documentModel.importedFile.toString() !== ""
        onTriggered: unitDialog.askAgain(documentModel)
    }

    Action {
        id: addFilesAction

        text: qsTr("A&dd Files…")
        shortcut: window.firstShortcut("file.add")
        enabled: openAction.enabled
        onTriggered: addFilesDialog.open()
    }

    Action {
        id: saveAction

        text: qsTr("&Save")
        shortcut: window.firstShortcut("file.save")
        enabled: !window.hasOpenDialog && !window.isSaving && documentModel.objectCount > 0
        onTriggered: window.save()
    }

    Action {
        id: saveAsAction

        text: qsTr("Save &As…")
        shortcut: window.firstShortcut("file.save_as")
        enabled: saveAction.enabled
        onTriggered: window.saveAs()
    }

    Action {
        id: exportAction

        text: qsTr("&Export…")
        shortcut: window.firstShortcut("file.export")
        enabled: !window.hasOpenDialog && exporter.fileName === "" && documentModel.objectCount > 0
        onTriggered: window.chooseExport(false)
    }

    Action {
        id: exportSelectionAction

        text: qsTr("Export Se&lection…")
        shortcut: window.firstShortcut("file.export_selection")
        enabled: exportAction.enabled && documentModel.selectedCount > 0
        onTriggered: window.chooseExport(true)
    }

    Action {
        id: slicerAction

        text: qsTr("Open in %1").arg(Slicer.name)
        shortcut: window.firstShortcut("file.open_in_slicer")
        enabled: saveAction.enabled && exporter.fileName === ""
        onTriggered: window.openInSlicer()
    }

    Action {
        id: undoAction

        text: outlineTool.isActive ? qsTr("&Undo Drawing") : meshEditTool.canUndoSelecting ? qsTr("&Undo Selecting") : documentModel.undoName === "" ? qsTr("&Undo") : qsTr("&Undo %1").arg(documentModel.undoName)
        shortcut: window.firstShortcut("edit.undo")
        enabled: !window.hasOpenDialog && (outlineTool.isActive ? outlineTool.canUndo : documentModel.undoName !== "" || meshEditTool.canUndoSelecting)
        onTriggered: outlineTool.isActive ? outlineTool.undo() : meshEditTool.canUndoSelecting ? meshEditTool.undoSelecting() : documentModel.undo()
    }

    Action {
        id: redoAction

        text: outlineTool.isActive ? qsTr("&Redo Drawing") : meshEditTool.canRedoSelecting ? qsTr("&Redo Selecting") : documentModel.redoName === "" ? qsTr("&Redo") : qsTr("&Redo %1").arg(documentModel.redoName)
        shortcut: window.firstShortcut("edit.redo")
        enabled: !window.hasOpenDialog && (outlineTool.isActive ? outlineTool.canRedo : documentModel.redoName !== "" || meshEditTool.canRedoSelecting)
        onTriggered: outlineTool.isActive ? outlineTool.redo() : meshEditTool.canRedoSelecting ? meshEditTool.redoSelecting() : documentModel.redo()
    }

    Action {
        id: settingsAction

        text: qsTr("&Settings…")
        shortcut: window.firstShortcut("edit.settings")
        enabled: !window.hasOpenDialog
        onTriggered: settingsDialog.open()
    }

    Action {
        id: customizeAction

        text: qsTr("Customi&ze Controls…")
        shortcut: window.firstShortcut("edit.controls")
        enabled: settingsAction.enabled
        onTriggered: settingsDialog.openControls()
    }

    Action {
        id: pluginsAction

        text: qsTr("Plu&gins…")
        shortcut: window.firstShortcut("edit.plugins")
        enabled: settingsAction.enabled
        onTriggered: settingsDialog.openPlugins()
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
        // These start something else in the mesh of a part.
        checkable: !meshEditTool.isActive
        checked: checkable && viewport.arrangeTool === 0
        enabled: window.viewportAvailable
        ActionGroup.group: toolGroup
        onTriggered: viewport.trigger("arrange.move")
    }

    Action {
        id: rotateAction

        text: qsTr("&Rotate")
        checkable: !meshEditTool.isActive
        checked: checkable && viewport.arrangeTool === 1
        enabled: window.viewportAvailable
        ActionGroup.group: toolGroup
        onTriggered: viewport.trigger("arrange.rotate")
    }

    Action {
        id: scaleAction

        text: qsTr("S&cale")
        checkable: !meshEditTool.isActive
        checked: checkable && viewport.arrangeTool === 2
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

        text: qsTr("W&ireframe")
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
        id: sectionAction

        text: qsTr("Sec&tion")
        checkable: true
        checked: sectionView.isActive
        enabled: window.viewportAvailable && documentModel.objectCount > 0
        onTriggered: viewport.trigger("view.section")
    }

    Action {
        id: measureAction

        text: qsTr("&Measure")
        checkable: true
        checked: measureTool.isActive
        enabled: window.viewportAvailable && documentModel.objectCount > 0
        onTriggered: viewport.trigger("view.measure")
    }

    Action {
        id: orthographicAction

        text: qsTr("O&rthographic")
        checkable: true
        checked: UserSettings.orthographic
        enabled: window.viewportAvailable
        onTriggered: UserSettings.orthographic = checked
    }

    // Their keys are in the list of actions, which the viewport does.
    ActionGroup {
        id: modeActions
    }

    Action {
        id: previewAction

        text: qsTr("Print &Preview")
        checkable: true
        checked: !UserSettings.designMode
        enabled: window.viewportAvailable
        ActionGroup.group: modeActions
        onTriggered: UserSettings.designMode = false
    }

    Action {
        id: designAction

        text: qsTr("&Design")
        checkable: true
        checked: UserSettings.designMode
        enabled: window.viewportAvailable
        ActionGroup.group: modeActions
        onTriggered: UserSettings.designMode = true
    }

    Action {
        id: snapToObjectsAction

        text: qsTr("Snap to &Objects")
        checkable: true
        checked: UserSettings.snapsToObjects
        enabled: window.viewportAvailable
        onTriggered: UserSettings.snapsToObjects = checked
    }

    Action {
        id: snapToGridAction

        text: qsTr("Snap to &Grid")
        checkable: true
        checked: UserSettings.snapsToGrid
        enabled: window.viewportAvailable
        onTriggered: UserSettings.snapsToGrid = checked
    }

    Action {
        id: groundSettingsAction

        text: qsTr("&Ground Settings…")
        shortcut: window.firstShortcut("view.ground_settings")
        enabled: !window.hasOpenDialog
        onTriggered: groundDialog.open()
    }

    Action {
        id: showCubeAction

        text: qsTr("View &Cube")
        shortcut: window.firstShortcut("view.show_cube")
        checkable: true
        checked: UserSettings.showCube
        enabled: !window.hasOpenDialog
        onTriggered: UserSettings.showCube = checked
    }

    Action {
        id: darkForNowAction

        text: qsTr("&Dark for Now")
        shortcut: window.firstShortcut("view.dark_for_now")
        checkable: true
        checked: window.isDark
        onTriggered: {
            UserSettings.showForNow(checked);
            checked = Qt.binding(() => window.isDark);
        }
    }

    Action {
        id: showObjectListAction

        text: qsTr("&Object List")
        shortcut: window.firstShortcut("view.show_object_list")
        checkable: true
        checked: window.showsObjectList
        onTriggered: {
            window.showsObjectList = checked;
            checked = Qt.binding(() => window.showsObjectList);
        }
    }

    Action {
        id: showToolNamesAction

        text: qsTr("Names in the Tool&bar")
        shortcut: window.firstShortcut("view.show_tool_names")
        checkable: true
        checked: UserSettings.showToolNames
        onTriggered: UserSettings.showToolNames = checked
    }

    Action {
        id: showTooltipsAction

        text: qsTr("&Tooltips")
        shortcut: window.firstShortcut("view.show_tooltips")
        checkable: true
        checked: UserSettings.showTooltips
        onTriggered: UserSettings.showTooltips = checked
    }

    Action {
        id: showFaultsAction

        text: qsTr("&Faults")
        shortcut: window.firstShortcut("view.show_faults")
        checkable: true
        checked: UserSettings.showFaults
        enabled: !window.hasOpenDialog
        onTriggered: UserSettings.showFaults = checked
    }

    Action {
        id: repairScriptsAction

        text: qsTr("Repair S&cripts…")
        shortcut: window.firstShortcut("edit.repair_scripts")
        enabled: window.viewportAvailable && !window.hasOpenDialog && !meshEditTool.isEditing && repairTool.state !== 2
        onTriggered: repairScriptsDialog.open()
    }

    Action {
        id: plateSettingsAction

        text: qsTr("&Plate Settings…")
        shortcut: window.firstShortcut("arrange.plate_settings")
        enabled: !window.hasOpenDialog
        onTriggered: plateDialog.open()
    }

    Action {
        id: aboutAction

        text: qsTr("&About Mulciber")
        shortcut: window.firstShortcut("help.about")
        enabled: !window.hasOpenDialog
        onTriggered: aboutDialog.open()
    }

    Action {
        id: checkForUpdatesAction

        text: qsTr("Check for &Updates…")
        shortcut: window.firstShortcut("help.check_for_updates")
        enabled: !window.hasOpenDialog
        onTriggered: Updates.check()
    }

    Action {
        id: showLogAction

        text: qsTr("Show &Log File")
        shortcut: window.firstShortcut("help.show_log")
        enabled: !window.hasOpenDialog && AppLog.file.toString() !== ""
        onTriggered: Qt.openUrlExternally(AppLog.file)
    }

    Action {
        id: quitAction

        text: qsTr("&Quit")
        shortcut: window.firstShortcut("file.quit")
        onTriggered: Windows.closeOthers(window, () => window.close())
    }

    component ViewItem: ActionItem {
        required property Viewport view
        // How many objects must be selected.
        property int selectionNeeded: 0
        // It also does something with what is selected in a mesh.
        readonly property bool worksOnMesh: ["edit.delete", "view.zoom_to_selection"].includes(actionId)

        enabled: view.visible && (view.document.selectedCount >= selectionNeeded || (worksOnMesh && (view.meshEditTool?.count ?? 0) > 0))
        onTriggered: view.trigger(actionId)
    }

    component MeshItem: ViewItem {
        view: viewport
        enabled: meshEditTool.isEditing
    }

    component HoleItem: ViewItem {
        view: viewport
        enabled: view.visible && documentModel.canInsertHole
    }


    menuBar: MenuBar {
        ActionMenu {
            objectName: "fileMenu"
            title: qsTr("&File")

            ActionItem {
                action: newAction
                actionId: "file.new"
            }
            ActionItem {
                objectName: "newWindowItem"
                action: newWindowAction
                actionId: "file.new_window"
            }
            ActionItem {
                action: openAction
                actionId: "file.open"
            }
            ActionItem {
                action: openInNewWindowAction
                actionId: "file.open_in_new_window"
            }
            ActionItem {
                action: openAgainAction
                actionId: "file.open_again"
            }
            MenuSeparator {}
            ActionItem {
                action: saveAction
                actionId: "file.save"
            }
            ActionItem {
                action: saveAsAction
                actionId: "file.save_as"
            }
            MenuSeparator {}
            ActionItem {
                action: exportAction
                actionId: "file.export"
            }
            ActionItem {
                action: exportSelectionAction
                actionId: "file.export_selection"
            }
            ActionItem {
                action: slicerAction
                actionId: "file.open_in_slicer"
            }
            MenuSeparator {}
            ActionItem {
                action: closeWindowAction
                actionId: "file.close_window"
            }
            ActionItem {
                action: quitAction
                actionId: "file.quit"
            }
        }

        ActionMenu {
            objectName: "editMenu"
            title: qsTr("&Edit")

            ActionItem {
                action: undoAction
                actionId: "edit.undo"
            }
            ActionItem {
                action: redoAction
                actionId: "edit.redo"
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
                text: qsTr("&Invert Selection")
                actionId: "select.invert"
                view: viewport
            }
            ViewItem {
                text: qsTr("Clear Selectio&n")
                actionId: "select.clear"
                view: viewport
            }
            MenuSeparator {}
            ActionItem {
                action: customizeAction
                actionId: "edit.controls"
            }
            ActionItem {
                action: pluginsAction
                actionId: "edit.plugins"
            }
            ActionItem {
                action: settingsAction
                actionId: "edit.settings"
            }
        }

        ActionMenu {
            objectName: "insertMenu"
            title: qsTr("&Insert")

            ActionItem {
                action: addFilesAction
                actionId: "file.add"
            }
            MenuSeparator {}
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
            MenuSeparator {}
            ViewItem {
                text: qsTr("Te&xt")
                actionId: "insert.text"
                view: viewport
            }
            ActionItem {
                objectName: "textOnFaceItem"
                text: qsTr("Text on a &Face…")
                actionId: "insert.text_on_face"
                checkable: true
                checked: textTool.isActive
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("insert.text_on_face")
            }
            ActionItem {
                objectName: "outlineItem"
                text: qsTr("Outli&ne…")
                actionId: "insert.outline"
                checkable: true
                checked: outlineTool.isActive
                enabled: window.viewportAvailable
                onTriggered: viewport.trigger("insert.outline")
            }
            MenuSeparator {}
            ActionItem {
                objectName: "screwHoleItem"
                text: qsTr("Sc&rew Hole…")
                actionId: "insert.screw_hole"
                checkable: true
                checked: screwTool.isActive
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("insert.screw_hole")
            }
            ActionMenu {
                objectName: "holeMenu"
                title: qsTr("Ho&le")
                enabled: viewport.visible && documentModel.canInsertHole

                HoleItem {
                    text: qsTr("&Box")
                    actionId: "insert.hole_box"
                }
                HoleItem {
                    text: qsTr("&Cylinder")
                    actionId: "insert.hole_cylinder"
                }
                HoleItem {
                    text: qsTr("C&one")
                    actionId: "insert.hole_cone"
                }
                HoleItem {
                    text: qsTr("&Pyramid")
                    actionId: "insert.hole_pyramid"
                }
                HoleItem {
                    text: qsTr("&Sphere")
                    actionId: "insert.hole_sphere"
                }
                HoleItem {
                    text: qsTr("&Wedge")
                    actionId: "insert.hole_wedge"
                }
                HoleItem {
                    text: qsTr("&Hexagonal Prism")
                    actionId: "insert.hole_hexagonal_prism"
                }
                HoleItem {
                    text: qsTr("T&etrahedron")
                    actionId: "insert.hole_tetrahedron"
                }
                HoleItem {
                    text: qsTr("&Torus")
                    actionId: "insert.hole_torus"
                }
                HoleItem {
                    text: qsTr("T&ube")
                    actionId: "insert.hole_tube"
                }
            }
            MenuSeparator {}
            ActionItem {
                objectName: "copiesItem"
                text: qsTr("&Make Copies…")
                actionId: "edit.copies"
                checkable: true
                checked: copyTool.isActive
                enabled: viewport.visible && documentModel.selectedCount > 0
                onTriggered: viewport.trigger("edit.copies")
            }
        }

        ActionMenu {
            objectName: "objectMenu"
            title: qsTr("&Object")

            ViewItem {
                text: qsTr("Re&name…")
                actionId: "edit.rename"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("Move &Up in the List")
                actionId: "edit.move_up"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("Move &Down in the List")
                actionId: "edit.move_down"
                view: viewport
                selectionNeeded: 1
            }
            MenuSeparator {}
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
            ViewItem {
                text: qsTr("&Hide")
                actionId: "view.hide"
                view: viewport
                selectionNeeded: 1
            }
            ActionItem {
                objectName: "isolateItem"
                actionId: "view.isolate"
                text: qsTr("Show Only &Selection")
                checkable: true
                checked: documentModel.isIsolated
                enabled: window.viewportAvailable && (documentModel.isIsolated || documentModel.selectedCount > 0)
                onTriggered: viewport.trigger("view.isolate")
            }
            ViewItem {
                text: qsTr("Show &Everything")
                actionId: "view.show_all"
                view: viewport
                enabled: view.visible && (documentModel.hasHidden || documentModel.isIsolated)
            }
        }

        ActionMenu {
            objectName: "arrangeMenu"
            title: qsTr("&Arrange")

            ActionItem {
                action: moveAction
                actionId: "arrange.move"
            }
            ActionItem {
                action: rotateAction
                actionId: "arrange.rotate"
            }
            ActionItem {
                action: scaleAction
                actionId: "arrange.scale"
            }
            ActionMenu {
                objectName: "mirrorMenu"
                title: qsTr("Mirr&or")

                ViewItem {
                    text: qsTr("Left to Right (&X)")
                    actionId: "arrange.mirror_x"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("Front to Back (&Y)")
                    actionId: "arrange.mirror_y"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("Top to Bottom (&Z)")
                    actionId: "arrange.mirror_z"
                    view: viewport
                    selectionNeeded: 1
                }
            }
            ActionMenu {
                title: qsTr("Nu&dge")

                ViewItem {
                    text: qsTr("&Left")
                    actionId: "arrange.nudge_left"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("&Right")
                    actionId: "arrange.nudge_right"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("&Back")
                    actionId: "arrange.nudge_back"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("&Front")
                    actionId: "arrange.nudge_front"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("&Up")
                    actionId: "arrange.nudge_up"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("&Down")
                    actionId: "arrange.nudge_down"
                    view: viewport
                    selectionNeeded: 1
                }
                MenuSeparator {}
                ViewItem {
                    text: qsTr("Left a Little")
                    actionId: "arrange.nudge_left_small"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("Right a Little")
                    actionId: "arrange.nudge_right_small"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("Back a Little")
                    actionId: "arrange.nudge_back_small"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("Front a Little")
                    actionId: "arrange.nudge_front_small"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("Up a Little")
                    actionId: "arrange.nudge_up_small"
                    view: viewport
                    selectionNeeded: 1
                }
                ViewItem {
                    text: qsTr("Down a Little")
                    actionId: "arrange.nudge_down_small"
                    view: viewport
                    selectionNeeded: 1
                }
            }
            ActionMenu {
                objectName: "pivotMenu"
                title: qsTr("Rotation Cen&ter")

                ViewItem {
                    text: qsTr("&Place Rotation Center")
                    actionId: "arrange.place_pivot"
                    view: viewport
                    selectionNeeded: 1
                }
                ActionItem {
                    objectName: "objectAxesItem"
                    actionId: "arrange.switch_axes"
                    text: qsTr("Use the Object's &Axes")
                    checkable: true
                    checked: documentModel.usesObjectAxes
                    onTriggered: documentModel.usesObjectAxes = checked
                }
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
            ActionItem {
                objectName: "placeAgainstItem"
                text: qsTr("Place Agai&nst…")
                actionId: "arrange.place_against"
                checkable: true
                checked: placeTool.isActive
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("arrange.place_against")
            }
            PushMenu {
                objectName: "pushMenu"
                view: viewport
                enabled: viewport.visible && documentModel.selectedCount > 0
            }
            AlignMenu {
                objectName: "alignMenu"
                view: viewport
                enabled: viewport.visible && documentModel.selectedCount > 1
            }
            MenuSeparator {}
            ActionMenu {
                objectName: "snapMenu"
                title: qsTr("Sna&p")

                ActionItem {
                    action: snapToObjectsAction
                    actionId: "arrange.snap_to_objects"
                }
                ActionItem {
                    action: snapToGridAction
                    actionId: "arrange.snap_to_grid"
                }
            }
            ActionItem {
                objectName: "workPlaneItem"
                text: qsTr("&Work Plane…")
                actionId: "view.work_plane"
                checkable: true
                checked: workPlaneTool.isActive
                enabled: viewport.visible
                onTriggered: viewport.trigger("view.work_plane")
            }
            MenuSeparator {}
            ViewItem {
                text: qsTr("&Auto-Arrange")
                actionId: "arrange.on_plates"
                view: viewport
                enabled: view.visible && !UserSettings.designMode && documentModel.objectCount > 0
            }
            ActionMenu {
                objectName: "platesMenu"
                title: qsTr("Plat&es")

                ViewItem {
                    text: qsTr("&Add Plate")
                    actionId: "arrange.add_plate"
                    view: viewport
                    enabled: view.visible && !UserSettings.designMode && documentModel.canAddPlate
                }
                ActionMenu {
                    id: plateMenu

                    objectName: "plateMenu"
                    title: qsTr("&Move to Plate")
                    enabled: viewport.visible && !UserSettings.designMode && documentModel.selectedCount > 0 && documentModel.plateCount > 1

                    Instantiator {
                        model: documentModel.plateCount
                        onObjectAdded: (index, object) => plateMenu.insertItem(index, object as MenuItem)
                        onObjectRemoved: (index, object) => plateMenu.removeItem(object as MenuItem)

                        delegate: MenuItem {
                            required property int index

                            text: qsTr("Plate %1").arg(index + 1)
                            onTriggered: documentModel.moveSelectionToPlate(index)
                        }
                    }
                }
                ActionMenu {
                    id: deletePlateMenu

                    objectName: "deletePlateMenu"
                    title: qsTr("&Delete Plate")
                    enabled: viewport.visible && !UserSettings.designMode && documentModel.plateCount > 1

                    Instantiator {
                        model: documentModel.plateCount
                        onObjectAdded: (index, object) => deletePlateMenu.insertItem(index, object as MenuItem)
                        onObjectRemoved: (index, object) => deletePlateMenu.removeItem(object as MenuItem)

                        delegate: MenuItem {
                            required property int index

                            text: qsTr("Plate %1").arg(index + 1)
                            onTriggered: documentModel.removePlate(index)
                        }
                    }
                }
                ActionItem {
                    action: plateSettingsAction
                    actionId: "arrange.plate_settings"
                }
            }
        }

        ActionMenu {
            objectName: "combineMenu"
            title: qsTr("&Combine")

            ViewItem {
                text: qsTr("&Merge")
                actionId: "edit.merge"
                view: viewport
                selectionNeeded: 2
            }
            ViewItem {
                text: qsTr("&Join Touching…")
                actionId: "edit.join"
                view: viewport
                selectionNeeded: 2
            }
            MenuSeparator {}
            ViewItem {
                text: qsTr("&Subtract")
                actionId: "edit.subtract"
                view: viewport
                selectionNeeded: 2
            }
            ViewItem {
                text: qsTr("Subtract from &All")
                actionId: "edit.subtract_from_all"
                view: viewport
                selectionNeeded: 1
            }
            ViewItem {
                text: qsTr("&Intersect")
                actionId: "edit.intersect"
                view: viewport
                selectionNeeded: 2
            }
            ViewItem {
                text: qsTr("&Cut Holes")
                actionId: "edit.cut_holes"
                view: viewport
                enabled: view.visible && documentModel.hasHoles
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
                text: qsTr("Se&parate Pieces")
                actionId: "edit.separate"
                view: viewport
                selectionNeeded: 1
            }
        }

        ActionMenu {
            objectName: "modifyMenu"
            title: qsTr("&Modify")

            ViewItem {
                text: qsTr("S&plit…")
                actionId: "edit.split"
                view: viewport
                selectionNeeded: 1
            }
            ActionItem {
                objectName: "moveFaceItem"
                text: qsTr("Move &Face…")
                actionId: "edit.move_face"
                checkable: true
                checked: faceTool.isActive
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("edit.move_face")
            }
            ActionItem {
                objectName: "edgeItem"
                text: qsTr("Roun&d Edges…")
                actionId: "edit.round_edges"
                checkable: true
                checked: edgeTool.isActive
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("edit.round_edges")
            }
            ActionItem {
                objectName: "threadItem"
                text: qsTr("Scre&w Thread…")
                actionId: "edit.thread"
                checkable: true
                checked: threadTool.isActive
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("edit.thread")
            }
            ActionItem {
                objectName: "extrudeItem"
                text: qsTr("E&xtrude Down…")
                actionId: "edit.extrude_down"
                checkable: true
                checked: extrudeTool.isActive
                enabled: window.viewportAvailable && (documentModel.selectedCount > 0 || extrudeTool.isActive)
                onTriggered: viewport.trigger("edit.extrude_down")
            }
            ActionItem {
                objectName: "hollowItem"
                text: qsTr("Ho&llow…")
                actionId: "edit.hollow"
                checkable: true
                checked: hollowTool.isActive
                enabled: window.viewportAvailable && (documentModel.selectedCount > 0 || hollowTool.isActive)
                onTriggered: viewport.trigger("edit.hollow")
            }
            ActionItem {
                objectName: "thickenItem"
                text: qsTr("Thic&ken…")
                actionId: "edit.thicken"
                checkable: true
                checked: thickenTool.isActive
                enabled: window.viewportAvailable && (documentModel.selectedCount > 0 || thickenTool.isActive)
                onTriggered: viewport.trigger("edit.thicken")
            }
            MenuSeparator {}
            ActionItem {
                objectName: "offsetItem"
                text: qsTr("&Grow or Shrink…")
                actionId: "edit.offset"
                checkable: true
                checked: offsetTool.isActive
                enabled: window.viewportAvailable && (documentModel.selectedCount > 0 || offsetTool.isActive)
                onTriggered: viewport.trigger("edit.offset")
            }
            ActionItem {
                objectName: "simplifyItem"
                text: qsTr("Si&mplify…")
                actionId: "edit.simplify"
                checkable: true
                checked: simplifyTool.isActive
                enabled: window.viewportAvailable && (documentModel.selectedCount > 0 || simplifyTool.isActive)
                onTriggered: viewport.trigger("edit.simplify")
            }
            ActionItem {
                objectName: "smoothItem"
                text: qsTr("&Smooth Surface…")
                actionId: "edit.smooth"
                checkable: true
                checked: smoothTool.isActive
                enabled: window.viewportAvailable && (documentModel.selectedCount > 0 || smoothTool.isActive)
                onTriggered: viewport.trigger("edit.smooth")
            }
            ViewItem {
                text: documentModel.selectedCount > 0 ? qsTr("&Repair") : qsTr("&Repair Everything")
                actionId: "edit.repair"
                view: viewport
                enabled: view.visible && documentModel.objectCount > 0
            }
            ActionItem {
                objectName: "repairScriptsItem"
                action: repairScriptsAction
                actionId: "edit.repair_scripts"
            }
            ActionItem {
                objectName: "editMeshItem"
                text: qsTr("Edi&t Mesh…")
                actionId: "edit.mesh"
                checkable: true
                checked: meshEditTool.isActive
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("edit.mesh")
            }
            ActionMenu {
                objectName: "meshMenu"
                title: qsTr("While Editing a Mes&h")
                enabled: meshEditTool.isEditing

                MeshItem {
                    text: qsTr("Select &Vertices")
                    actionId: "mesh.vertices"
                }
                MeshItem {
                    text: qsTr("Select &Edges")
                    actionId: "mesh.edges"
                }
                MeshItem {
                    text: qsTr("Select &Triangles")
                    actionId: "mesh.triangles"
                }
                MeshItem {
                    text: qsTr("Select &Shells")
                    actionId: "mesh.shells"
                }
                MenuSeparator {}
                Menu {
                    objectName: "meshBrushMenu"
                    title: qsTr("&Brush and Lasso")

                    MeshItem {
                        text: qsTr("&Use the Brush")
                        actionId: "mesh.brush"
                        checkable: true
                        checked: meshEditTool.reach === MeshEditTool.Brush
                    }
                    MeshItem {
                        text: qsTr("&Bigger")
                        actionId: "mesh.brush_bigger"
                    }
                    MeshItem {
                        text: qsTr("&Smaller")
                        actionId: "mesh.brush_smaller"
                    }
                    MeshItem {
                        text: qsTr("&Lasso Instead of a Box")
                        actionId: "mesh.lasso"
                        checkable: true
                        checked: meshEditTool.hasLasso
                    }
                }
                Menu {
                    objectName: "meshSelectionMenu"
                    title: qsTr("&Change Selection")

                    MeshItem {
                        text: qsTr("&Grow")
                        actionId: "mesh.grow"
                    }
                    MeshItem {
                        text: qsTr("&Shrink")
                        actionId: "mesh.shrink"
                    }
                    MeshItem {
                        text: qsTr("All &Connected")
                        actionId: "mesh.connected"
                    }
                    MeshItem {
                        text: qsTr("Sa&ve…")
                        actionId: "mesh.save_selection"
                        enabled: meshEditTool.isEditing && meshEditTool.count > 0
                    }
                }
                MenuSeparator {}
                MeshItem {
                    text: qsTr("Extr&ude")
                    actionId: "mesh.extrude"
                }
                MeshItem {
                    text: qsTr("&Line Up")
                    actionId: "mesh.line_up"
                }
                MeshItem {
                    text: qsTr("&Merge")
                    actionId: "mesh.merge"
                }
                MeshItem {
                    text: qsTr("&Add Faces")
                    actionId: "mesh.add_faces"
                }
                MeshItem {
                    text: qsTr("D&ivide")
                    actionId: "mesh.divide"
                }
                MeshItem {
                    text: qsTr("Remes&h")
                    actionId: "mesh.remesh"
                }
                MeshItem {
                    text: qsTr("Sim&plify")
                    actionId: "mesh.simplify"
                }
                MeshItem {
                    text: qsTr("Sm&ooth")
                    actionId: "mesh.smooth"
                }
                MeshItem {
                    text: qsTr("E&xtract…")
                    actionId: "mesh.extract"
                }
                MenuSeparator {}
                MeshRepairMenu {
                    objectName: "meshRepairMenu"
                    view: viewport
                    isEditing: meshEditTool.isEditing
                }
                MeshItem {
                    text: qsTr("&Done")
                    actionId: "mesh.leave"
                }
            }
            MenuSeparator {}
            PluginMenu {
                objectName: "pluginToolMenu"
                title: qsTr("Tools of Plugi&ns")
                enabled: window.viewportAvailable && Plugins.tools.length > 0
                hasSelection: documentModel.selectedCount > 0
                onActionChosen: id => viewport.trigger(id)
            }
        }

        ActionMenu {
            objectName: "paintMenu"
            title: qsTr("&Paint")

            ActionItem {
                objectName: "paintBrushItem"
                text: qsTr("&Brush…")
                actionId: "edit.paint_brush"
                checkable: true
                checked: colorTool.isActive && colorTool.target === ColorTool.Brush
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("edit.paint_brush")
            }
            ActionItem {
                objectName: "colorItem"
                text: qsTr("&Color…")
                actionId: "edit.color"
                checkable: true
                checked: colorTool.isActive && colorTool.target !== ColorTool.Brush
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("edit.color")
            }
            MenuSeparator {}
            ActionItem {
                objectName: "selectFacesItem"
                text: qsTr("&Select Faces…")
                actionId: "select.faces"
                checkable: true
                checked: faceSelectTool.isActive
                enabled: window.viewportAvailable && documentModel.objectCount > 0
                onTriggered: viewport.trigger("select.faces")
            }
        }

        ActionMenu {
            objectName: "checkMenu"
            title: qsTr("Chec&k")

            ActionItem {
                action: measureAction
                actionId: "view.measure"
            }
            ActionItem {
                objectName: "dimensionsItem"
                text: qsTr("&Dimensions")
                actionId: "view.dimensions"
                checkable: true
                checked: UserSettings.showDimensions
                enabled: viewport.visible
                onTriggered: viewport.trigger("view.dimensions")
            }
            ActionItem {
                action: sectionAction
                actionId: "view.section"
            }
            MenuSeparator {}
            ActionItem {
                objectName: "overhangItem"
                text: qsTr("Over&hangs")
                actionId: "view.overhangs"
                checkable: true
                checked: overhangTool.isActive
                enabled: viewport.visible && documentModel.objectCount > 0
                onTriggered: viewport.trigger("view.overhangs")
            }
            ActionItem {
                objectName: "thinWallItem"
                text: qsTr("Thin &Walls")
                actionId: "view.thin_walls"
                checkable: true
                checked: thinWallTool.isActive
                enabled: viewport.visible && documentModel.objectCount > 0
                onTriggered: viewport.trigger("view.thin_walls")
            }
            ActionItem {
                objectName: "checkFitItem"
                text: qsTr("Check F&it")
                actionId: "view.check_fit"
                checkable: true
                checked: fitTool.isActive
                enabled: viewport.visible && documentModel.objectCount > 0
                onTriggered: viewport.trigger("view.check_fit")
            }
            ActionItem {
                objectName: "balanceItem"
                text: qsTr("&Center of Mass")
                actionId: "view.balance"
                checkable: true
                checked: balanceTool.isActive
                enabled: viewport.visible && documentModel.objectCount > 0
                onTriggered: viewport.trigger("view.balance")
            }
            ActionItem {
                action: showFaultsAction
                actionId: "view.show_faults"
            }
        }

        ActionMenu {
            objectName: "viewMenu"
            title: qsTr("&View")

            ActionItem {
                action: zoomToFitAction
                actionId: "view.zoom_to_fit"
            }
            ViewItem {
                text: qsTr("Zoom to &Selection")
                actionId: "view.zoom_to_selection"
                view: viewport
            }
            ActionMenu {
                objectName: "viewpointMenu"
                title: qsTr("&Viewpoint")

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
            ActionMenu {
                title: qsTr("&Move the View")

                ViewItem {
                    text: qsTr("Zoom &In")
                    actionId: "camera.zoom_in"
                    view: viewport
                }
                ViewItem {
                    text: qsTr("Zoom &Out")
                    actionId: "camera.zoom_out"
                    view: viewport
                }
                MenuSeparator {}
                ViewItem {
                    text: qsTr("Orbit Left")
                    actionId: "camera.orbit_left"
                    view: viewport
                }
                ViewItem {
                    text: qsTr("Orbit Right")
                    actionId: "camera.orbit_right"
                    view: viewport
                }
                ViewItem {
                    text: qsTr("Orbit Up")
                    actionId: "camera.orbit_up"
                    view: viewport
                }
                ViewItem {
                    text: qsTr("Orbit Down")
                    actionId: "camera.orbit_down"
                    view: viewport
                }
                MenuSeparator {}
                ViewItem {
                    text: qsTr("Pan Left")
                    actionId: "camera.pan_left"
                    view: viewport
                }
                ViewItem {
                    text: qsTr("Pan Right")
                    actionId: "camera.pan_right"
                    view: viewport
                }
                ViewItem {
                    text: qsTr("Pan Up")
                    actionId: "camera.pan_up"
                    view: viewport
                }
                ViewItem {
                    text: qsTr("Pan Down")
                    actionId: "camera.pan_down"
                    view: viewport
                }
            }
            MenuSeparator {}
            ActionItem {
                objectName: "previewItem"
                action: previewAction
                actionId: UserSettings.designMode ? "view.switch_mode" : ""
            }
            ActionItem {
                objectName: "designItem"
                action: designAction
                actionId: UserSettings.designMode ? "" : "view.switch_mode"
            }
            ActionMenu {
                objectName: "groundMenu"
                title: qsTr("&Ground")

                ViewItem {
                    objectName: "placeOriginItem"
                    text: qsTr("Place Orig&in")
                    actionId: "view.place_origin"
                    view: viewport
                    enabled: view.visible && UserSettings.designMode
                }
                ActionItem {
                    action: groundSettingsAction
                    actionId: "view.ground_settings"
                }
            }
            MenuSeparator {}
            ActionItem {
                action: shadedAction
                actionId: "view.shaded"
            }
            ActionItem {
                action: edgesAction
                actionId: "view.edges"
            }
            ActionItem {
                action: wireframeAction
                actionId: "view.wireframe"
            }
            ActionItem {
                action: xrayAction
                actionId: "view.xray"
            }
            ActionItem {
                objectName: "smoothShadingItem"
                text: qsTr("Sm&ooth Shading")
                actionId: "view.smooth_shading"
                checkable: true
                checked: UserSettings.smoothShading
                enabled: window.viewportAvailable
                onTriggered: viewport.trigger("view.smooth_shading")
            }
            ActionItem {
                action: orthographicAction
                actionId: "view.switch_projection"
            }
            ViewItem {
                objectName: "nextPaintingItem"
                text: qsTr("&Next Kind of Painting")
                actionId: "view.next_painting"
                view: viewport
                enabled: view.visible && viewport.paintLayers.length > 1
            }
            MenuSeparator {}
            ActionMenu {
                objectName: "showMenu"
                title: qsTr("Sho&w")

                ActionItem {
                    action: showCubeAction
                    actionId: "view.show_cube"
                }
                ActionItem {
                    action: showObjectListAction
                    actionId: "view.show_object_list"
                }
                ActionItem {
                    action: showToolNamesAction
                    actionId: "view.show_tool_names"
                }
                ActionItem {
                    objectName: "showTooltipsItem"
                    action: showTooltipsAction
                    actionId: "view.show_tooltips"
                }
                MenuSeparator {}
                ActionItem {
                    action: darkForNowAction
                    actionId: "view.dark_for_now"
                }
            }
        }

        ActionMenu {
            objectName: "helpMenu"
            title: qsTr("&Help")

            ActionItem {
                action: checkForUpdatesAction
                actionId: "help.check_for_updates"
            }
            ActionItem {
                action: showLogAction
                actionId: "help.show_log"
            }
            ActionItem {
                action: aboutAction
                actionId: "help.about"
            }
        }
    }

    // Starts an action that was chosen in a toolbar.
    function start(id: string) {
        const target = windowActions[id];
        if (target)
            target.trigger();
        else
            viewport.trigger(id);
    }

    // Not a Column, which would find its height only later.
    header: Item {
        implicitHeight: meshEditTool.isActive ? meshToolBar.implicitHeight : mainToolBar.implicitHeight

        MainToolBar {
            id: mainToolBar

            objectName: "mainToolBar"
            width: parent.width
            visible: !meshEditTool.isActive
            view: viewport
            document: documentModel
            sectionIsOn: sectionView.isActive
            measureIsOn: measureTool.isActive
            placeIsOn: placeTool.isActive
            screwIsOn: screwTool.isActive
            faceIsOn: faceTool.isActive
            colorIsOn: colorTool.isActive && colorTool.target !== ColorTool.Brush
            paintBrushIsOn: colorTool.isActive && colorTool.target === ColorTool.Brush
            faceSelectIsOn: faceSelectTool.isActive
            hollowIsOn: hollowTool.isActive
            simplifyIsOn: simplifyTool.isActive
            pluginToolIsOn: pluginTool.isActive
            smoothIsOn: smoothTool.isActive
            offsetIsOn: offsetTool.isActive
            edgeIsOn: edgeTool.isActive
            threadIsOn: threadTool.isActive
            thickenIsOn: thickenTool.isActive
            extrudeIsOn: extrudeTool.isActive
            copiesIsOn: copyTool.isActive
            textIsOn: textTool.isActive
            outlineIsOn: outlineTool.isActive
            canUndo: undoAction.enabled
            canRedo: redoAction.enabled
            workPlaneIsOn: workPlaneTool.isActive || documentModel.hasWorkPlane
            fitIsOn: fitTool.isActive
            balanceIsOn: balanceTool.isActive
            overhangsAreOn: overhangTool.isActive
            thinWallsAreOn: thinWallTool.isActive
            canSave: saveAction.enabled
            canOpenInSlicer: slicerAction.enabled
            isDark: window.isDark
            showsObjectList: window.showsObjectList
            onActionChosen: id => window.start(id)
        }

        MeshToolBar {
            id: meshToolBar

            objectName: "meshToolBar"
            width: parent.width
            visible: meshEditTool.isActive
            view: viewport
            tool: meshEditTool
            changeTool: meshChangeTool
            document: documentModel
            onActionChosen: id => window.start(id)
            onEscaped: viewport.forceActiveFocus()
        }
    }

    footer: Column {
        UpdateBar {
            objectName: "updateBar"
            width: parent.width
            onRestartRequested: window.restartToUpdate()
            onNotesRequested: updateNotesDialog.open()
        }
        ToolBar {
            width: parent.width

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
                        const counts = [documentModel.objectCount, documentModel.triangleCount].map(count => count.toLocaleString(Qt.locale(), "f", 0));
                        if (UserSettings.designMode)
                            return qsTr("Objects: %1 · Triangles: %2").arg(counts[0]).arg(counts[1]);
                        return qsTr("Objects: %1 · Triangles: %2 · Plate: %3 × %4 %5").arg(counts[0]).arg(counts[1]).arg(plate[0]).arg(plate[1]).arg(UserSettings.unitName) + (documentModel.plateCount === 1 && documentModel.objectCount > 0 && documentModel.plateUsage.length === 1 ? " · " + qsTr("Used: %1 %").arg(Math.round(documentModel.plateUsage[0] * 100)) : "");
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
        section: sectionView
        measureTool: measureTool
        placeTool: placeTool
        screwTool: screwTool
        faceTool: faceTool
        colorTool: colorTool
        faceSelectTool: faceSelectTool
        meshEditTool: meshEditTool
        meshChangeTool: meshChangeTool
        meshFaults: meshFaultModel
        hollowTool: hollowTool
        simplifyTool: simplifyTool
        pluginTool: pluginTool
        smoothTool: smoothTool
        offsetTool: offsetTool
        edgeTool: edgeTool
        threadTool: threadTool
        thickenTool: thickenTool
        extrudeTool: extrudeTool
        copyTool: copyTool
        workPlaneTool: workPlaneTool
        textTool: textTool
        outlineTool: outlineTool
        fitTool: fitTool
        balanceTool: balanceTool
        overhangTool: overhangTool
        thinWallTool: thinWallTool
        repairTool: repairTool
        onRenameRequested: {
            window.showsObjectList = true;
            objectPanel.rename();
        }
        onWindowActionRequested: action => {
            const target = window.windowActions[action];
            if (target.enabled)
                target.trigger();
        }
        showFaults: UserSettings.showFaults
        coveredAreas: [modeSwitch, paintingPane, viewCube, transformBar, sectionBar, workPlaneSign, fitBar, balanceBar, overhangBar, thinWallBar].filter(item => item.visible).map(item => Qt.rect(item.x - x, item.y - y, item.width, item.height)).concat(objectPanel.hasCard ? [objectPanel.cardArea] : [])
        selectionColor: ViewColors.selection
        cutterColor: ViewColors.cut
        dimensionColor: ViewColors.ink
        negativeColor: ViewColors.hole
        edgeColor: Qt.alpha(ViewColors.ink, 0.6)
        holeColor: ViewColors.opening
        overhangColor: ViewColors.overhang
        crowdedEdgeColor: ViewColors.sharedEdge
        crossingColor: ViewColors.crossing
        repairColor: ViewColors.repaired
        backgroundColor: ViewColors.background
        gridColor: ViewColors.grid
        objectColor: ViewColors.object
        unpaintedColor: ViewColors.unpainted
        paintedHereColor: "#2f6fd8"
        paintedNotHereColor: "#d32f2f"
        xAxisColor: ViewColors.xAxis
        yAxisColor: ViewColors.yAxis
        zAxisColor: ViewColors.zAxis
        activeHandleColor: ViewColors.ink

        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("3D view")

        Repeater {
            model: viewport.plateLabels

            Label {
                required property int index
                required property string modelData

                readonly property point spot: viewport.plateSpots[index] ?? Qt.point(-1, -1)

                objectName: "plateLabel" + index
                x: spot.x
                y: spot.y + 4
                visible: text !== "" && spot.x >= 0 && spot.y >= 0
                textFormat: Text.PlainText
                opacity: 0.7
                color: ViewColors.ink
                text: modelData
            }
        }

        Repeater {
            model: viewport.axisLabels

            Label {
                required property int index
                required text
                required property real spotX
                required property real spotY
                required property int axis

                objectName: "axisLabel" + index
                x: spotX
                y: spotY
                textFormat: Text.PlainText
                style: Text.Outline
                styleColor: viewport.backgroundColor
                color: axis === 0 ? viewport.xAxisColor : axis === 1 ? viewport.yAxisColor : axis === 2 ? viewport.zAxisColor : ViewColors.ink
            }
        }

        Rectangle {
            x: viewport.selectionBox.x
            y: viewport.selectionBox.y
            width: viewport.selectionBox.width
            height: viewport.selectionBox.height
            visible: width > 0 || height > 0
            color: Qt.alpha(ViewColors.selection, 0.2)
            border.color: ViewColors.selection
        }

        LineItem {
            objectName: "lassoLine"
            anchors.fill: viewport
            visible: viewport.lasso.length > 1
            points: viewport.lasso
            color: ViewColors.selection
            rimColor: ViewColors.background
        }

        // Two rings, so that one of them can be seen on any color.
        Rectangle {
            objectName: "brushCircle"
            x: viewport.brushCircle.x
            y: viewport.brushCircle.y
            width: viewport.brushCircle.width
            height: viewport.brushCircle.height
            visible: width > 0
            radius: width / 2
            color: "transparent"
            border.color: ViewColors.selection
            border.width: 2

            Rectangle {
                anchors.fill: parent
                anchors.margins: -1
                radius: width / 2
                color: "transparent"
                border.color: ViewColors.background
            }
        }

        Repeater {
            model: viewport.dimensionLabels

            DimensionLabel {
                objectName: "dimensionLabel" + index
                lineColor: viewport.dimensionColor
                canRemove: measureTool.isActive
                onRemoved: measureTool.removeDimension(axis)
            }
        }

        Label {
            objectName: "distanceLabel"
            x: viewport.measureSpot.x + 10
            y: viewport.measureSpot.y - height / 2
            visible: viewport.measureSpot.x >= 0 && text !== ""
            padding: 3
            textFormat: Text.PlainText
            text: measureTool.distance

            background: Rectangle {
                color: systemPalette.window
                border.color: viewport.cutterColor
                radius: 3
            }
        }
    }

    PaintingPane {
        id: paintingPane

        objectName: "paintingPane"
        anchors.left: modeSwitch.left
        anchors.top: modeSwitch.bottom
        anchors.topMargin: 8
        visible: window.viewportAvailable && viewport.paintLayers.length > 1
        view: viewport
    }

    Pane {
        id: modeSwitch

        objectName: "modeSwitch"
        anchors.left: viewport.left
        anchors.top: noticeBar.visible ? noticeBar.bottom : viewport.top
        anchors.margins: 12
        padding: 2
        visible: window.viewportAvailable

        background: Rectangle {
            color: systemPalette.window
            border.color: systemPalette.mid
            radius: 4
        }

        RowLayout {
            spacing: 2

            ActionButton {
                objectName: "previewButton"
                action: previewAction
                actionId: "view.switch_mode"
                text: qsTr("Print Preview")
                tip: Controls.toolTips["view.switch_mode.preview"]
            }
            ActionButton {
                objectName: "designButton"
                action: designAction
                actionId: "view.switch_mode"
                text: qsTr("Design")
                tip: Controls.toolTips["view.switch_mode.design"]
            }
        }
    }

    Pane {
        id: workPlaneSign

        objectName: "workPlaneSign"
        anchors.left: modeSwitch.left
        anchors.top: modeSwitch.bottom
        anchors.topMargin: 8
        padding: 6
        visible: window.viewportAvailable && documentModel.hasWorkPlane && !workPlaneTool.isActive

        background: Rectangle {
            color: systemPalette.window
            border.color: systemPalette.highlight
            radius: 4
        }

        RowLayout {
            spacing: 6

            Label {
                text: qsTr("On a work plane")
            }
            PushButton {
                objectName: "changeWorkPlane"
                focusPolicy: Qt.TabFocus
                text: qsTr("Change")
                tip: qsTr("Chooses another plane.")
                onClicked: viewport.trigger("view.work_plane")
            }
            PushButton {
                objectName: "leaveWorkPlane"
                focusPolicy: Qt.TabFocus
                text: qsTr("Back to Ground")
                tip: qsTr("New shapes stand on the ground again.")
                onClicked: workPlaneTool.leavePlane()
            }
        }
    }

    ViewCube {
        id: viewCube

        objectName: "viewCube"
        anchors.right: viewport.right
        anchors.top: noticeBar.visible ? noticeBar.bottom : viewport.top
        anchors.margins: 12
        width: 110
        height: 110
        visible: window.viewportAvailable && UserSettings.showCube
        view: viewport
        faceColor: systemPalette.button
        textColor: systemPalette.buttonText
        highlightColor: systemPalette.highlight

        Accessible.role: Accessible.Graphic
        Accessible.name: qsTr("View cube")
        Accessible.description: qsTr("Turns the view. The View menu has the same views.")
    }

    TransformBar {
        id: transformBar

        objectName: "transformBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && documentModel.selectedCount > 0 && solidTool.mode < 0 && !measureTool.isActive && !placeTool.isActive && !screwTool.isActive && !faceTool.isActive && !colorTool.isActive && !faceSelectTool.isActive && !meshEditTool.isActive && !hollowTool.isActive && !simplifyTool.isActive && !pluginTool.isActive && !smoothTool.isActive && !offsetTool.isActive && !edgeTool.isActive && !threadTool.isActive && !thickenTool.isActive && !extrudeTool.isActive && !copyTool.isActive && !workPlaneTool.isActive && !textTool.isActive && !outlineTool.isActive && repairTool.state === 0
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
        onRepairChosen: repairTool.startFor(solidTool)
    }

    RepairBar {
        id: repairBar

        objectName: "repairBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && repairTool.isShown
        tool: repairTool
        onChangePlaceChosen: viewport.zoomToRepairChange()
        onEscaped: viewport.forceActiveFocus()
    }

    MeasureBar {
        id: measureBar

        objectName: "measureBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && measureTool.isActive
        tool: measureTool
        onEscaped: viewport.forceActiveFocus()
    }

    PlaceBar {
        id: placeBar

        objectName: "placeBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && placeTool.isActive
        tool: placeTool
        onEscaped: viewport.forceActiveFocus()
    }

    ScrewBar {
        id: screwBar

        objectName: "screwBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && screwTool.isActive
        tool: screwTool
        onEscaped: viewport.forceActiveFocus()
    }

    FaceBar {
        id: faceBar

        objectName: "faceBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && faceTool.isActive
        tool: faceTool
        onEscaped: viewport.forceActiveFocus()
    }

    MeshChangeBar {
        id: meshChangeBar

        objectName: "meshChangeBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && meshChangeTool.mode !== MeshChangeTool.Off
        tool: meshChangeTool
        onEscaped: viewport.forceActiveFocus()
        onProblemShown: viewport.zoomToMeshProblem()
    }

    ColorBar {
        id: colorBar

        objectName: "colorBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && colorTool.isActive
        tool: colorTool
        document: documentModel
        onEscaped: viewport.forceActiveFocus()
    }

    FaceSelectBar {
        id: faceSelectBar

        objectName: "faceSelectBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && faceSelectTool.isActive
        tool: faceSelectTool
        colorTool: colorTool
        onEscaped: viewport.forceActiveFocus()
    }

    HollowBar {
        id: hollowBar

        objectName: "hollowBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && hollowTool.isActive
        tool: hollowTool
        onEscaped: viewport.forceActiveFocus()
    }

    PluginToolBar {
        id: pluginToolBar

        objectName: "pluginToolBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && pluginTool.isActive
        tool: pluginTool
        onEscaped: viewport.forceActiveFocus()
    }

    SimplifyBar {
        id: simplifyBar

        objectName: "simplifyBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && simplifyTool.isActive
        tool: simplifyTool
        onEscaped: viewport.forceActiveFocus()
    }

    SmoothBar {
        id: smoothBar

        objectName: "smoothBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && smoothTool.isActive
        tool: smoothTool
        onEscaped: viewport.forceActiveFocus()
    }

    ThreadBar {
        id: threadBar

        objectName: "threadBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && threadTool.isActive
        tool: threadTool
        onEscaped: viewport.forceActiveFocus()
    }

    EdgeBar {
        id: edgeBar

        objectName: "edgeBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && edgeTool.isActive
        tool: edgeTool
        onEscaped: viewport.forceActiveFocus()
    }

    OffsetBar {
        id: offsetBar

        objectName: "offsetBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && offsetTool.isActive
        tool: offsetTool
        onEscaped: viewport.forceActiveFocus()
    }

    ThickenBar {
        id: thickenBar

        objectName: "thickenBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && thickenTool.isActive
        tool: thickenTool
        onPlacesShown: viewport.zoomToThickenPlaces()
        onEscaped: viewport.forceActiveFocus()
    }

    ExtrudeBar {
        id: extrudeBar

        objectName: "extrudeBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && extrudeTool.isActive
        tool: extrudeTool
        onEscaped: viewport.forceActiveFocus()
    }

    CopiesBar {
        id: copiesBar

        objectName: "copiesBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && copyTool.isActive
        tool: copyTool
        onEscaped: viewport.forceActiveFocus()
    }

    WorkPlaneBar {
        id: workPlaneBar

        objectName: "workPlaneBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && workPlaneTool.isActive
        tool: workPlaneTool
        onEscaped: viewport.forceActiveFocus()
    }

    TextBar {
        id: textBar

        objectName: "textBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && textTool.isActive
        tool: textTool
    }

    OutlineBar {
        id: outlineBar

        objectName: "outlineBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: viewport.bottom
        anchors.bottomMargin: 12
        visible: window.viewportAvailable && outlineTool.isActive
        tool: outlineTool
        hasObjects: documentModel.objectCount > 0
        onEscaped: viewport.forceActiveFocus()
    }

    SectionBar {
        id: sectionBar

        objectName: "sectionBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.top: noticeBar.visible ? noticeBar.bottom : viewport.top
        anchors.topMargin: 12
        visible: window.viewportAvailable && sectionView.isActive
        section: sectionView
        onEscaped: viewport.forceActiveFocus()
    }

    FitBar {
        id: fitBar

        objectName: "fitBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.top: sectionBar.visible ? sectionBar.bottom : sectionBar.top
        anchors.topMargin: sectionBar.visible ? 8 : 0
        visible: window.viewportAvailable && fitTool.isActive
        tool: fitTool
        overlapColor: viewport.holeColor
        nearColor: viewport.crossingColor
        onEscaped: viewport.forceActiveFocus()
    }

    BalanceBar {
        id: balanceBar

        objectName: "balanceBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.top: fitBar.visible ? fitBar.bottom : fitBar.top
        anchors.topMargin: fitBar.visible ? 8 : 0
        visible: window.viewportAvailable && balanceTool.isActive
        tool: balanceTool
    }

    OverhangBar {
        id: overhangBar

        objectName: "overhangBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.top: balanceBar.visible ? balanceBar.bottom : balanceBar.top
        anchors.topMargin: balanceBar.visible ? 8 : 0
        visible: window.viewportAvailable && overhangTool.isActive
        tool: overhangTool
        markColor: viewport.overhangColor
        onEscaped: viewport.forceActiveFocus()
    }

    // Instead of the one above, since both mark with the same color.
    ThinWallBar {
        id: thinWallBar

        objectName: "thinWallBar"
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.top: overhangBar.top
        visible: window.viewportAvailable && thinWallTool.isActive
        tool: thinWallTool
        markColor: viewport.overhangColor
        onEscaped: viewport.forceActiveFocus()
    }

    Pane {
        anchors.horizontalCenter: viewport.horizontalCenter
        anchors.bottom: transformBar.visible ? transformBar.top : solidToolBar.visible ? solidToolBar.top : measureBar.visible ? measureBar.top : placeBar.visible ? placeBar.top : screwBar.visible ? screwBar.top : faceBar.visible ? faceBar.top : edgeBar.visible ? edgeBar.top : threadBar.visible ? threadBar.top : colorBar.visible ? colorBar.top : faceSelectBar.visible ? faceSelectBar.top : copiesBar.visible ? copiesBar.top : workPlaneBar.visible ? workPlaneBar.top : textBar.visible ? textBar.top : repairBar.visible ? repairBar.top : viewport.bottom
        anchors.bottomMargin: 8
        visible: dragLabel.text !== ""

        Label {
            id: dragLabel

            objectName: "dragLabel"
            font.pixelSize: 20
            text: viewport.picking === 1 ? qsTr("Click the face to lay on the plate") : viewport.picking === 2 ? qsTr("Click the point to turn and scale around") : viewport.picking === 3 ? qsTr("Click the point where the axes begin") : viewport.dragText
        }
    }

    ObjectPanel {
        id: objectPanel

        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        room: parent.width / 2
        cardTop: viewCube.visible ? viewCube.y + viewCube.height + 8 : (noticeBar.visible ? noticeBar.height : 0) + 12
        visible: !isEmpty
        showsList: window.showsObjectList
        document: documentModel
        meshTool: meshEditTool
        meshFaults: meshFaultModel
        onMeshActionChosen: action => viewport.trigger(action)
        onShellZoomed: viewport.trigger("view.zoom_to_selection")
        onExtractChosen: viewport.trigger("mesh.extract")
        onEscaped: viewport.forceActiveFocus()
        onFaultChosen: row => viewport.zoomToFault(faults, row)
        canRepair: window.viewportAvailable && !window.hasOpenDialog && repairTool.state !== 2
        onRepairChosen: viewport.trigger("edit.repair")
        onCutHolesChosen: viewport.trigger("edit.cut_holes")
        onEditOutlineChosen: viewport.editOutline()
        onHoleChosen: row => {
            solidTool.cancel();
            measureTool.isActive = false;
            placeTool.isActive = false;
            screwTool.isActive = false;
            faceTool.isActive = false;
            colorTool.isActive = false;
            faceSelectTool.isActive = false;
            meshEditTool.isActive = false;
            hollowTool.isActive = false;
            simplifyTool.isActive = false;
            pluginTool.isActive = false;
            smoothTool.isActive = false;
            offsetTool.isActive = false;
            edgeTool.isActive = false;
            threadTool.isActive = false;
            thickenTool.isActive = false;
            extrudeTool.isActive = false;
            copyTool.isActive = false;
            workPlaneTool.isActive = false;
            textTool.isActive = false;
            outlineTool.isActive = false;
            repairTool.startHole(faults, row);
        }
    }

    ColumnLayout {
        anchors.centerIn: viewport
        visible: window.viewportAvailable && documentModel.objectCount === 0 && documentModel.loadingName === "" && !outlineTool.isActive
        spacing: 12

        Label {
            Layout.alignment: Qt.AlignHCenter
            font.pixelSize: 20
            color: ViewColors.ink
            text: qsTr("Drop a 3D model here")
        }
        PushButton {
            Layout.alignment: Qt.AlignHCenter
            action: openAction
            tip: Controls.toolTips["file.open"]
            actionId: "file.open"
        }
    }

    ProgressPane {
        anchors.centerIn: viewport
        visible: documentModel.loadingName !== ""
        text: qsTr("Opening %1").arg(documentModel.loadingName)
        progress: documentModel.loadingProgress
        onCanceled: documentModel.cancelOpening()
    }

    ProgressPane {
        objectName: "exportPane"
        anchors.centerIn: viewport
        visible: exporter.fileName !== "" && documentModel.loadingName === ""
        text: qsTr("Exporting %1").arg(exporter.fileName)
        progress: exporter.progress
        onCanceled: exporter.cancel()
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
            PushButton {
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

        // A user profile, if it is dropped alone.
        property url settingsFile
        // The same for a plugin.
        property url pluginFile
        property int unknownCount: 0
        property bool hasProject: false
        property bool hasFolder: false
        // Where they would go.
        property point spot

        // What dropping will do.
        readonly property string description: {
            if (settingsFile.toString() !== "")
                return qsTr("Import settings from “%1”").arg(window.fileNameOf(settingsFile));
            if (pluginFile.toString() !== "")
                return qsTr("Install the plugin “%1”").arg(window.fileNameOf(pluginFile));
            if (files.length === 0)
                return hasFolder ? qsTr("Mulciber can't open any file in this folder") : qsTr("Mulciber can't open this kind of file");
            const name = window.fileNameOf(files[0]);
            const what = files.length > 1 ? qsTr("%1 files").arg(files.length) : qsTr("“%1”").arg(name);
            let text = "";
            if (window.isEmpty && files.length === 1)
                text = qsTr("Open “%1”").arg(name);
            else if (UserSettings.designMode && !hasProject)
                text = documentModel.objectCount > 0 ? qsTr("Make a new project with %1, or add to this one").arg(what) : qsTr("Add %1").arg(what);
            else if (hasProject)
                text = files.length > 1 ? qsTr("Open a project, or add %1").arg(what) : qsTr("Open “%1”, or add its objects").arg(name);
            else {
                const plate = documentModel.plateCount > 1 ? qsTr("plate %1").arg(documentModel.plateNear(spot)) : qsTr("the plate");
                text = documentModel.objectCount > 0 ? qsTr("Make a new project with %1, or add to %2").arg(what).arg(plate) : qsTr("Add %1 to %2").arg(what).arg(plate);
            }
            return unknownCount > 0 ? qsTr("%1\nFiles of another kind, which can't be opened: %2").arg(text).arg(unknownCount) : text;
        }

        function offer(urls: list<url>) {
            const all = documentModel.withoutFolders(urls);
            files = all.filter(url => documentModel.canOpen(url));
            unknownCount = all.length - files.length;
            hasFolder = urls.some(url => documentModel.isFolder(url));
            settingsFile = urls.length === 1 && files.length === 0 && profileDialog.isProfile(urls[0]) ? urls[0] : "";
            pluginFile = urls.length === 1 && Plugins.isPackage(urls[0]) ? urls[0] : "";
            hasProject = files.some(url => documentModel.isProject(url));
        }

        function pointAt(x: real, y: real) {
            spot = viewport.spotAt(viewport.mapFromItem(dropArea, x, y));
        }

        // Some systems tell only now what was dragged.
        function finish(urls: list<url>): bool {
            offer(urls);
            if (settingsFile.toString() !== "") {
                profileDialog.importFrom(settingsFile);
                return true;
            }
            if (pluginFile.toString() !== "") {
                Plugins.lookAt(pluginFile);
                return true;
            }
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

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// The tools of the plugins that are in use.
ActionMenu {
    id: menu

    required property bool hasSelection

    signal actionChosen(string actionId)

    Instantiator {
        model: Plugins.tools
        onObjectAdded: (index, object) => menu.insertItem(index, object as MenuItem)
        onObjectRemoved: (index, object) => menu.removeItem(object as MenuItem)

        delegate: ActionItem {
            required property var modelData

            objectName: modelData.actionId
            actionId: modelData.actionId
            // The names come from plugins, so "&" isn't for a key here.
            text: qsTr("%1…").arg(modelData.name.replace(/&/g, "&&"))
            enabled: menu.hasSelection || !modelData.needsSelection
            onTriggered: menu.actionChosen(actionId)
        }
    }
}

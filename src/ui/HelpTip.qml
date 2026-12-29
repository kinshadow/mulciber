pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// The tooltip of the button that it is in. Works for dimmed ones too.
Item {
    id: tip

    objectName: "helpTip"

    // What the button does, in a sentence.
    property string text: ""
    // What has to be done first, if it is dimmed.
    property string need: ""
    // Its name, if the button shows only a picture. This is there even if tooltips are off.
    property string name: ""
    // The action of the table that does the same, for its shortcut.
    property string actionId: ""
    property bool usable: target.enabled
    // While something else is open there.
    property bool isQuiet: false

    readonly property Item target: parent
    readonly property string shortcut: Controls.inputTexts[actionId] ?? ""
    // Also for screen readers, whether tooltips are on or not.
    readonly property string full: [text, usable ? "" : need, shortcut !== "" ? qsTr("Shortcut: %1").arg(shortcut) : ""].filter(line => line !== "").join("\n")
    readonly property string shown: [name, UserSettings.showTooltips ? full : ""].filter(line => line !== "").join("\n")
    readonly property bool isOpen: loader.active
    readonly property bool isOver: {
        if (!hover.hovered || !target.visible)
            return false;
        const place = hover.parent.mapToItem(target, hover.point.position);
        return target.contains(place);
    }

    anchors.fill: parent

    // A dimmed item gets no pointer, but what it is in does.
    HoverHandler {
        id: hover

        parent: tip.target.enabled ? tip.target : tip.target.parent
    }

    Loader {
        id: loader

        active: tip.isOver && tip.shown !== "" && !tip.isQuiet

        sourceComponent: ToolTip {
            id: popup

            parent: tip
            // Below, so that it doesn't cover what a bar says or the tabs. Goes above if there is no room.
            y: tip.height + 4
            delay: 600
            visible: true
            contentWidth: Math.min(label.implicitWidth, 320)

            contentItem: Text {
                id: label

                text: tip.shown
                textFormat: Text.PlainText
                font: popup.font
                wrapMode: Text.Wrap
                color: popup.palette.toolTipText
            }
        }
    }
}

import QtQuick
import QtQuick.Controls

// The edge of the object list, which can be dragged to change its width (SE8). The arrow keys do
// it too, and a double click goes between pictures only and the usual width.
Item {
    id: edge

    // Of the list, as UserSettings has it.
    required property int listWidth
    // The right side of the list is at the right side of this.
    required property Item space
    // The width while the edge is being dragged, or -1.
    readonly property int draggedWidth: area.wanted
    readonly property bool isDragged: area.wanted >= 0

    function step(wider: bool) {
        UserSettings.listWidth = UserSettings.nextListWidth(listWidth, wider);
    }

    implicitWidth: 8
    activeFocusOnTab: true
    Accessible.role: Accessible.Slider
    Accessible.name: qsTr("Width of the object list")
    Accessible.description: qsTr("The left and right arrow keys change it.")
    Accessible.onIncreaseAction: step(true)
    Accessible.onDecreaseAction: step(false)
    Keys.onShortcutOverride: event => event.accepted = event.modifiers === Qt.NoModifier && (event.key === Qt.Key_Left || event.key === Qt.Key_Right)
    Keys.onLeftPressed: step(true)
    Keys.onRightPressed: step(false)

    SystemPalette {
        id: systemPalette
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        width: 3
        height: parent.height
        visible: area.containsMouse || edge.isDragged || edge.activeFocus
        color: systemPalette.highlight
    }

    MouseArea {
        id: area

        property int wanted: -1
        property real grabbedAt: 0

        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        cursorShape: Qt.SplitHCursor
        onPressed: mouse => grabbedAt = mouse.x - width / 2
        onPositionChanged: mouse => {
            if (pressed) {
                const place = mapToItem(edge.space, mouse.x - grabbedAt, 0).x;
                wanted = UserSettings.fittingListWidth(edge.space.width - place);
            }
        }
        onReleased: {
            if (wanted >= 0)
                UserSettings.listWidth = wanted;
            wanted = -1;
        }
        onCanceled: wanted = -1
        onDoubleClicked: UserSettings.listWidth = edge.listWidth === 0 ? UserSettings.usualListWidth() : 0
    }
}

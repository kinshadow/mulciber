import QtQuick.Controls

// Lines up what is selected with what was selected first, or makes equal gaps.
ActionMenu {
    id: menu

    required property Viewport view

    component AlignItem: ActionItem {
        required property Viewport view
        // How many objects must be selected.
        property int selectionNeeded: 2

        enabled: view.visible && view.document.selectedCount >= selectionNeeded
        onTriggered: view.trigger(actionId)
    }

    title: qsTr("Ali&gn")

    AlignItem {
        text: qsTr("&Left Sides")
        actionId: "arrange.align_left"
        view: menu.view
    }
    AlignItem {
        text: qsTr("Middles, Left to &Right")
        actionId: "arrange.align_middle_x"
        view: menu.view
    }
    AlignItem {
        text: qsTr("Right &Sides")
        actionId: "arrange.align_right"
        view: menu.view
    }
    MenuSeparator {}
    AlignItem {
        text: qsTr("&Front Sides")
        actionId: "arrange.align_front"
        view: menu.view
    }
    AlignItem {
        text: qsTr("Middles, Front to Bac&k")
        actionId: "arrange.align_middle_y"
        view: menu.view
    }
    AlignItem {
        text: qsTr("&Back Sides")
        actionId: "arrange.align_back"
        view: menu.view
    }
    MenuSeparator {}
    AlignItem {
        text: qsTr("Botto&ms")
        actionId: "arrange.align_bottom"
        view: menu.view
    }
    AlignItem {
        text: qsTr("Middles, Bottom to &Top")
        actionId: "arrange.align_middle_z"
        view: menu.view
    }
    AlignItem {
        text: qsTr("To&ps")
        actionId: "arrange.align_top"
        view: menu.view
    }
    MenuSeparator {}
    AlignItem {
        text: qsTr("Equal Gaps, Left to Right (&X)")
        actionId: "arrange.equal_gaps_x"
        view: menu.view
        selectionNeeded: 3
    }
    AlignItem {
        text: qsTr("Equal Gaps, Front to Back (&Y)")
        actionId: "arrange.equal_gaps_y"
        view: menu.view
        selectionNeeded: 3
    }
    AlignItem {
        text: qsTr("Equal Gaps, Bottom to Top (&Z)")
        actionId: "arrange.equal_gaps_z"
        view: menu.view
        selectionNeeded: 3
    }
}

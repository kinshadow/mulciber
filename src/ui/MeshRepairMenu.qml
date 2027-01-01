import QtQuick.Controls

// Steps through the faults of the mesh that is edited, and repairs them.
ActionMenu {
    id: menu

    required property Viewport view
    required property bool isEditing

    component RepairItem: ActionItem {
        required property Viewport view

        onTriggered: view.trigger(actionId)
    }

    title: qsTr("&Repair")

    RepairItem {
        text: qsTr("&Next Fault")
        actionId: "mesh.next_fault"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("&Previous Fault")
        actionId: "mesh.previous_fault"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("&All Faults of This Kind")
        actionId: "mesh.all_faults"
        view: menu.view
        enabled: menu.isEditing
    }
    MenuSeparator {}
    RepairItem {
        text: qsTr("&Stitch Open Edges")
        actionId: "mesh.stitch"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("&Fill Holes")
        actionId: "mesh.fill_holes"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("&Turn Faces Over")
        actionId: "mesh.turn_faces"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("&Remove Double and Flat Faces")
        actionId: "mesh.remove_faulty"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("S&eparate Shared Edges")
        actionId: "mesh.split_shared"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("Resolve &Crossings")
        actionId: "mesh.resolve_crossings"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("Re&build Surface")
        actionId: "mesh.wrap"
        view: menu.view
        enabled: menu.isEditing
    }
    RepairItem {
        text: qsTr("Thic&ken Surface")
        actionId: "mesh.thicken"
        view: menu.view
        enabled: menu.isEditing
    }
}

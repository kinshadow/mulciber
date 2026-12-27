import QtQuick.Controls

// Moves what is selected until it touches something.
ActionMenu {
    id: menu

    required property Viewport view

    component PushItem: ActionItem {
        required property Viewport view

        onTriggered: view.trigger(actionId)
    }

    title: qsTr("P&ush Together")

    PushItem {
        text: qsTr("To the Le&ft")
        actionId: "arrange.push_left"
        view: menu.view
    }
    PushItem {
        text: qsTr("To the &Right")
        actionId: "arrange.push_right"
        view: menu.view
    }
    PushItem {
        text: qsTr("To the Fro&nt")
        actionId: "arrange.push_front"
        view: menu.view
    }
    PushItem {
        text: qsTr("To the &Back")
        actionId: "arrange.push_back"
        view: menu.view
    }
    PushItem {
        text: qsTr("&Down")
        actionId: "arrange.push_down"
        view: menu.view
    }
    PushItem {
        text: qsTr("&Up")
        actionId: "arrange.push_up"
        view: menu.view
    }
}

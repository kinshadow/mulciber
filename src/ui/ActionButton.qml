import QtQuick
import QtQuick.Controls

// A button of the toolbar for an action of the table. Its tooltip shows the input that does the same.
ToolButton {
    id: button

    required property string actionId
    property string hint: text.replace("&", "")

    ToolTip.visible: hovered && ToolTip.text !== ""
    ToolTip.delay: 600
    ToolTip.text: {
        const input = Controls.inputTexts[actionId] ?? "";
        return input === "" ? "" : Controls.withInput(hint, input);
    }
}

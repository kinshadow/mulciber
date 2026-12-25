import QtQuick
import QtQuick.Controls

// A number that can be typed. It is used after Enter, or when the keyboard goes elsewhere.
TextField {
    id: field

    required property string name
    required property double value
    property int decimals: 2

    // The user typed another number.
    signal entered(double number)

    // The user is done with the keyboard here.
    signal escaped

    property bool isEdited: false

    function show() {
        const scale = Math.pow(10, decimals);
        // Adding 0 turns "-0" into "0".
        text = (Math.round(value * scale) / scale + 0).toLocaleString(Qt.locale(), "f", decimals);
        isEdited = false;
    }

    function use() {
        if (!isEdited)
            return;
        let number = NaN;
        try {
            number = Number.fromLocaleString(Qt.locale(), text.trim());
        } catch (error)
        // Not a number, so the old one is shown again.
        {}
        isEdited = false;
        if (isFinite(number))
            entered(number);
        show();
    }

    implicitWidth: 84
    horizontalAlignment: Text.AlignRight
    selectByMouse: true
    inputMethodHints: Qt.ImhFormattedNumbersOnly
    Accessible.name: name
    Component.onCompleted: show()
    onValueChanged: {
        if (!isEdited)
            show();
    }
    onDecimalsChanged: show()
    onTextEdited: isEdited = true
    onEditingFinished: use()
    onActiveFocusChanged: {
        if (activeFocus)
            selectAll();
    }
    onAccepted: selectAll()
    Keys.onEscapePressed: {
        show();
        escaped();
    }
}

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The settings of the selected text.
FocusScope {
    id: panel

    required property DocumentModel document
    property alias hasText: settings.hasText

    // The user is done with the keyboard here.
    signal escaped

    // True while something is being typed, so that keys belong to it.
    readonly property bool hasKeyboard: activeFocus

    // To type at once, in place of what is there.
    function edit() {
        field.forceActiveFocus();
        field.selectAll();
    }

    implicitHeight: rows.implicitHeight
    implicitWidth: rows.implicitWidth

    component Setting: Row {
        id: setting

        required property string text
        required property string fieldName
        required property double value
        required property string unit
        property int decimals: UserSettings.unitDecimals

        signal entered(double number)

        spacing: 8

        Label {
            anchors.verticalCenter: parent.verticalCenter
            width: 90
            text: setting.text
        }
        NumberField {
            objectName: setting.fieldName
            name: setting.text
            value: setting.value
            decimals: setting.decimals
            onEntered: number => setting.entered(number)
            onEscaped: panel.escaped()
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: setting.unit
        }
    }

    TextSettings {
        id: settings

        // What the field showed last.
        property string shown: ""

        document: panel.document
        onChanged: {
            if (text === shown)
                return;
            shown = text;
            if (field.text !== text)
                field.text = text;
        }
    }

    ColumnLayout {
        id: rows

        anchors.fill: parent
        spacing: 4

        Label {
            font.bold: true
            text: settings.isOnFace ? qsTr("Text on a face") : qsTr("Text")
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 72

            TextArea {
                id: field

                objectName: "textField"
                enabled: !settings.isFontMissing
                textFormat: TextEdit.PlainText
                selectByMouse: true
                wrapMode: TextEdit.NoWrap
                KeyNavigation.priority: KeyNavigation.BeforeItem
                KeyNavigation.tab: fontBox
                Accessible.name: qsTr("Text")
                background: Rectangle {
                    color: field.palette.base
                    border.color: field.activeFocus ? field.palette.highlight : field.palette.mid
                }
                onTextChanged: {
                    if (activeFocus)
                        settings.text = text;
                }
                onActiveFocusChanged: {
                    if (activeFocus)
                        return;
                    settings.endTyping();
                    // If nothing could be printed, the last text is still there.
                    if (settings.hasText && text !== settings.text)
                        text = settings.text;
                }
                Keys.onEscapePressed: panel.escaped()
            }
        }

        Label {
            objectName: "textProblem"
            Layout.fillWidth: true
            visible: text !== ""
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: settings.isFontMissing ? qsTr("The font %1 isn't on this computer. The size can change, but for other words, choose another font.").arg(settings.font) : settings.problem
        }

        ComboBox {
            id: fontBox

            objectName: "textFontBox"
            Layout.fillWidth: true
            focusPolicy: Qt.TabFocus
            model: settings.fonts
            currentIndex: settings.fonts.indexOf(settings.font)
            displayText: settings.font
            Accessible.name: qsTr("Font")
            onActivated: index => settings.font = settings.fonts[index]
        }

        RowLayout {
            spacing: 4

            PushButton {
                objectName: "textBold"
                focusPolicy: Qt.TabFocus
                enabled: !settings.isFontMissing
                text: qsTr("Bold")
                need: qsTr("This font is not on this computer.")
                font.bold: true
                checkable: true
                checked: settings.isBold
                onToggled: settings.isBold = checked
            }
            PushButton {
                objectName: "textItalic"
                focusPolicy: Qt.TabFocus
                enabled: !settings.isFontMissing
                text: qsTr("Italic")
                need: qsTr("This font is not on this computer.")
                font.italic: true
                checkable: true
                checked: settings.isItalic
                onToggled: settings.isItalic = checked
            }
            ComboBox {
                objectName: "textAlignBox"
                Layout.fillWidth: true
                focusPolicy: Qt.TabFocus
                // In the order of TextAlign in core/geometry/text_shape.h.
                model: [qsTr("Left"), qsTr("Middle"), qsTr("Right")]
                currentIndex: settings.align
                Accessible.name: qsTr("Alignment")
                onActivated: index => settings.align = index
            }
        }

        ComboBox {
            objectName: "textUseBox"
            Layout.fillWidth: true
            focusPolicy: Qt.TabFocus
            model: settings.isOnFace ? [qsTr("Raised"), qsTr("Cut in")] : [qsTr("Lying"), qsTr("Standing")]
            currentIndex: settings.isOtherWay ? 1 : 0
            Accessible.name: settings.isOnFace ? qsTr("Raised or cut") : qsTr("Lying or standing")
            onActivated: index => settings.isOtherWay = index === 1
        }

        Setting {
            text: qsTr("Capital letters")
            fieldName: "textHeight"
            value: settings.height / UserSettings.unitMillimeters
            unit: UserSettings.unitName
            onEntered: number => settings.height = number * UserSettings.unitMillimeters
        }
        Setting {
            text: qsTr("Depth")
            fieldName: "textDepth"
            value: settings.depth / UserSettings.unitMillimeters
            unit: UserSettings.unitName
            onEntered: number => settings.depth = number * UserSettings.unitMillimeters
        }
        Setting {
            text: qsTr("Letter gap")
            fieldName: "textLetterGap"
            value: settings.letterGap
            decimals: 0
            unit: "%"
            onEntered: number => settings.letterGap = number
        }
        Setting {
            text: qsTr("Line distance")
            fieldName: "textLineDistance"
            value: settings.lineDistance
            decimals: 0
            unit: "%"
            onEntered: number => settings.lineDistance = number
        }
    }
}

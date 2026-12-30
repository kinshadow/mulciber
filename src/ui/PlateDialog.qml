pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// The size of the plates, and how they are used and shown. Changes take effect at once.
Dialog {
    id: dialog

    required property DocumentModel document

    readonly property real unit: UserSettings.unitMillimeters
    readonly property int decimals: unit === 1 ? 2 : 3

    anchors.centerIn: Overlay.overlay
    width: 640
    height: Math.min(640, Overlay.overlay ? Overlay.overlay.height - 24 : 640)
    modal: true
    title: qsTr("Plate Settings")
    standardButtons: Dialog.Close

    component Heading: Label {
        Layout.topMargin: 6
        font.bold: true
    }

    component LengthField: NumberField {
        id: lengthField

        required property real length

        signal chosen(real length)

        value: length / dialog.unit
        decimals: dialog.decimals
        onEntered: number => {
            chosen(number * dialog.unit);
            // The binding has the old value if it wasn't used.
            Qt.callLater(show);
        }
    }

    PlateOptions {
        id: options

        document: dialog.document
    }

    ColorDialog {
        id: colorDialog

        title: qsTr("Color of Plates")
        onAccepted: options.color = selectedColor
    }

    ScrollView {
        id: scroll

        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth - 12
            spacing: 8

            Heading {
                Layout.topMargin: 0
                text: qsTr("Plates of this document")
            }
            Label {
                Layout.fillWidth: true
                visible: options.hasPrinter
                wrapMode: Text.Wrap
                text: qsTr("This project is for a printer, and the file always keeps the plate of that printer. Another size only shows here whether everything fits. Choose the printer in Bambu Studio.")
            }
            PushButton {
                objectName: "showPrinterButton"
                visible: options.hasPrinter && !options.showsPrinter
                text: qsTr("Show the Printer's Plate")
                tip: qsTr("Goes back to the size in the settings of the printer.")
                onClicked: options.showPrinter()
            }
            RowLayout {
                spacing: 8

                ComboBox {
                    id: sizeBox

                    objectName: "plateBox"
                    Layout.preferredWidth: 330
                    model: options.names
                    currentIndex: options.current
                    displayText: options.current < 0 ? qsTr("Own size") : currentText
                    Accessible.name: qsTr("Printer")
                    onActivated: index => {
                        options.choose(index);
                        currentIndex = Qt.binding(() => options.current);
                    }
                    // Another list would otherwise forget it.
                    onModelChanged: currentIndex = Qt.binding(() => options.current)
                }
                PushButton {
                    objectName: "removePlateSizeButton"
                    visible: options.isOwn
                    text: qsTr("Forget This Size")
                    tip: qsTr("Takes this one out of the list of your own sizes.")
                    onClicked: options.removeOwn()
                }
            }
            RowLayout {
                spacing: 8

                Label {
                    text: qsTr("Width")
                }
                LengthField {
                    objectName: "plateWidthField"
                    name: qsTr("Width")
                    length: options.width
                    onChosen: length => options.setSize(length, options.depth, options.height)
                }
                Label {
                    text: qsTr("Depth")
                }
                LengthField {
                    objectName: "plateDepthField"
                    name: qsTr("Depth")
                    length: options.depth
                    onChosen: length => options.setSize(options.width, length, options.height)
                }
                Label {
                    text: qsTr("Height")
                }
                LengthField {
                    objectName: "plateHeightField"
                    name: qsTr("Height")
                    length: options.height
                    onChosen: length => options.setSize(options.width, options.depth, length)
                }
                Label {
                    text: UserSettings.unitName
                }
                TickBox {
                    objectName: "plateRoundBox"
                    text: qsTr("Round")
                    tip: qsTr("For printers with a round plate.")
                    checked: options.isRound
                    onToggled: {
                        options.setRound(checked);
                        checked = Qt.binding(() => options.isRound);
                    }
                }
            }
            Label {
                visible: options.blockedAreas.length > 0
                text: qsTr("Areas where nothing can be printed, from the front left corner:")
            }
            Repeater {
                // Only the number, so that a field stays while its area is changed.
                model: options.blockedAreas.length

                RowLayout {
                    id: area

                    required property int index
                    readonly property var place: options.blockedAreas[index] ?? ({
                            "left": 0,
                            "front": 0,
                            "width": 0,
                            "depth": 0
                        })

                    objectName: "areaRow" + index
                    spacing: 8

                    Label {
                        text: qsTr("From left")
                    }
                    LengthField {
                        name: qsTr("From left")
                        length: area.place.left
                        onChosen: length => options.setArea(area.index, length, area.place.front, area.place.width, area.place.depth)
                    }
                    Label {
                        text: qsTr("From front")
                    }
                    LengthField {
                        name: qsTr("From front")
                        length: area.place.front
                        onChosen: length => options.setArea(area.index, area.place.left, length, area.place.width, area.place.depth)
                    }
                    Label {
                        text: qsTr("Size")
                    }
                    LengthField {
                        objectName: "areaWidthField"
                        name: qsTr("Width of the area")
                        length: area.place.width
                        onChosen: length => options.setArea(area.index, area.place.left, area.place.front, length, area.place.depth)
                    }
                    Label {
                        text: "×"
                    }
                    LengthField {
                        name: qsTr("Depth of the area")
                        length: area.place.depth
                        onChosen: length => options.setArea(area.index, area.place.left, area.place.front, area.place.width, length)
                    }
                    RowButton {
                        objectName: "removeAreaButton"
                        tip: qsTr("Remove this area")
                        focusPolicy: Qt.TabFocus
                        picture: RowPicture.Bin
                        color: area.palette.windowText
                        onClicked: options.removeArea(area.index)
                    }
                }
            }
            RowLayout {
                spacing: 8

                PushButton {
                    objectName: "addAreaButton"
                    text: qsTr("Add Blocked Area")
                    tip: qsTr("Adds an area that objects must stay out of.")
                    onClicked: options.addArea()
                }
                PushButton {
                    objectName: "useAsDefaultButton"
                    enabled: !options.isDefault
                    text: options.isDefault ? qsTr("New documents have this plate") : qsTr("Use for New Documents")
                    onClicked: options.useAsDefault()
                }
            }
            RowLayout {
                spacing: 8

                TextField {
                    id: nameField

                    objectName: "plateNameField"
                    Layout.preferredWidth: 240
                    selectByMouse: true
                    placeholderText: qsTr("Name for this size")
                    Accessible.name: placeholderText
                    onAccepted: saveButton.clicked()
                }
                PushButton {
                    id: saveButton

                    objectName: "savePlateSizeButton"
                    enabled: nameField.text.trim() !== ""
                    text: qsTr("Add to My Sizes")
                    tip: qsTr("Keeps this size in the list for later.")
                    need: qsTr("Type a name for it first.")
                    onClicked: {
                        nameError.visible = !options.saveAs(nameField.text);
                        if (!nameError.visible)
                            nameField.clear();
                    }
                }
                Label {
                    id: nameError

                    Layout.fillWidth: true
                    visible: false
                    wrapMode: Text.Wrap
                    text: qsTr("This name can't be used.")
                }
            }

            Heading {
                text: qsTr("Arranging")
            }
            RowLayout {
                spacing: 8

                Label {
                    text: qsTr("Margin at the edge")
                }
                LengthField {
                    objectName: "plateMarginField"
                    name: qsTr("Margin at the edge")
                    length: options.margin
                    onChosen: length => options.margin = length
                }
                Label {
                    text: qsTr("Gap between objects")
                }
                LengthField {
                    objectName: "plateGapField"
                    name: qsTr("Gap between objects")
                    length: options.gap
                    onChosen: length => options.gap = length
                }
                Label {
                    text: UserSettings.unitName
                }
            }
            TickBox {
                objectName: "addPlatesBox"
                text: qsTr("Add plates if one isn't enough")
                checked: options.addsPlates
                onToggled: options.addsPlates = checked
            }

            Heading {
                text: qsTr("Looks")
            }
            RowLayout {
                spacing: 8

                TickBox {
                    objectName: "showGridBox"
                    text: qsTr("Grid with a line every")
                    checked: options.showsGrid
                    onToggled: options.showsGrid = checked
                }
                LengthField {
                    objectName: "gridStepField"
                    enabled: options.showsGrid
                    name: qsTr("Step of the grid")
                    length: options.gridStep
                    onChosen: length => options.gridStep = length
                }
                Label {
                    text: UserSettings.unitName
                }
            }
            TickBox {
                objectName: "showNamesBox"
                text: qsTr("Names and numbers")
                checked: options.showsNames
                onToggled: options.showsNames = checked
            }
            TickBox {
                objectName: "showSizeBox"
                text: qsTr("Size")
                checked: options.showsSize
                onToggled: options.showsSize = checked
            }
            TickBox {
                objectName: "showHeightBox"
                text: qsTr("Outline of the space that the printer reaches")
                checked: options.showsHeight
                onToggled: options.showsHeight = checked
            }
            RowLayout {
                spacing: 8

                Label {
                    text: qsTr("Color of the lines")
                }
                Rectangle {
                    implicitWidth: 24
                    implicitHeight: 24
                    visible: options.hasColor
                    color: options.color
                    border.color: dialog.palette.mid
                }
                PushButton {
                    text: qsTr("Choose…")
                    tip: qsTr("Chooses the color of the plates.")
                    onClicked: {
                        if (options.hasColor)
                            colorDialog.selectedColor = options.color;
                        colorDialog.open();
                    }
                }
                PushButton {
                    objectName: "usualColorButton"
                    enabled: options.hasColor
                    text: qsTr("Usual Color")
                    tip: qsTr("Goes back to the color that fits light or dark mode.")
                    need: qsTr("It has the usual color.")
                    onClicked: options.useUsualColor()
                }
            }
        }
    }
}

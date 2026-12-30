import QtQuick

// Says something about an object on its picture in the list, such as that it is locked (SE9). Each
// has another drawing, so that none needs its color to be known.
Rectangle {
    id: mark

    // A number from RowPicture.Picture.
    required property int picture
    property bool isOn: true

    implicitWidth: 16
    implicitHeight: 16
    radius: width / 2
    border.width: 1
    border.color: "white"
    color: picture === RowPicture.Exclamation ? "#c62828" : picture === RowPicture.Outside ? "#a84300" : "#37474f"

    RowPicture {
        anchors.centerIn: parent
        width: mark.width * 0.7
        height: width
        picture: mark.picture
        isOn: mark.isOn
        color: "white"
    }
}

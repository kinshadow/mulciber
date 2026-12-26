pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The version, and the licenses of everything in the app.
Dialog {
    id: dialog

    anchors.centerIn: Overlay.overlay
    width: 760
    height: 560
    modal: true
    title: qsTr("About Mulciber")
    standardButtons: Dialog.Close

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        RowLayout {
            spacing: 16

            Image {
                source: "qrc:/icon/mulciber.png"
                sourceSize: Qt.size(64, 64)
            }
            ColumnLayout {
                Label {
                    font.pixelSize: 20
                    text: qsTr("Mulciber %1").arg(AboutInfo.version)
                }
                Label {
                    text: qsTr("View and edit 3D models for printing. This list has the licenses of everything in it.")
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            ListView {
                id: list

                objectName: "licenseList"
                Layout.preferredWidth: 180
                Layout.fillHeight: true
                clip: true
                focus: true
                keyNavigationEnabled: true
                boundsBehavior: Flickable.StopAtBounds
                model: AboutInfo.licenses
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Licenses")
                delegate: ItemDelegate {
                    required property string modelData
                    required property int index

                    width: ListView.view.width
                    text: modelData
                    highlighted: ListView.isCurrentItem
                    onClicked: list.currentIndex = index
                }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true

                TextArea {
                    objectName: "licenseText"
                    readOnly: true
                    wrapMode: TextArea.Wrap
                    textFormat: TextEdit.PlainText
                    font.family: "monospace"
                    font.pixelSize: 12
                    text: AboutInfo.licenseText(AboutInfo.licenses[list.currentIndex] ?? "")
                    Accessible.name: qsTr("License text")
                }
            }
        }
    }
}

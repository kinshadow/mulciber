import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A custom shader that runs on whichever graphics API Qt has chosen.
ColumnLayout {
    id: root

    readonly property bool shadersAvailable: GraphicsInfo.api !== GraphicsInfo.Software

    ShaderEffect {
        id: wave

        property real phase
        property real frequency: frequencySlider.value
        property color lineColor: systemPalette.highlight
        property color backgroundColor: systemPalette.base

        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: root.shadersAvailable
        fragmentShader: "qrc:/shaders/wave.frag.qsb"

        SystemPalette {
            id: systemPalette
        }

        NumberAnimation on phase {
            from: 0
            to: 2 * Math.PI
            duration: 3000
            loops: Animation.Infinite
            running: root.visible
        }
    }

    Label {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: !root.shadersAvailable
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        text: qsTr("This view needs a graphics driver, and none is available.")
    }

    RowLayout {
        Layout.margins: 12

        Label {
            text: qsTr("Frequency")
        }

        Slider {
            id: frequencySlider

            Layout.fillWidth: true
            from: 1
            to: 10
            value: 3
            Accessible.name: qsTr("Frequency")
        }
    }
}

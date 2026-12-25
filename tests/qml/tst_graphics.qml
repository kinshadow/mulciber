import QtQuick
import QtTest
import App

TestCase {
    id: testCase

    name: "GraphicsView"
    when: windowShown
    width: 400
    height: 300
    visible: true

    Component {
        id: viewComponent

        GraphicsView {
            width: 400
            height: 300
        }
    }

    // Proves that the shader was compiled for this platform's graphics API and really ran.
    function test_shader_draws_the_wave() {
        if (GraphicsInfo.api === GraphicsInfo.Software)
            skip("no graphics driver");

        const view = createTemporaryObject(viewComponent, testCase);
        verify(waitForRendering(view));
        const image = grabImage(view);

        const colors = new Set();
        for (let y = 0; y < 200; ++y)
            colors.add(image.pixel(100, y).toString());
        verify(colors.size >= 2, "expected a line on a background, got " + colors.size + " color");
    }
}

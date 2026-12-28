import QtQuick
import QtTest
import App

// The pictures of the toolbar.
TestCase {
    id: testCase

    name: "Icons"
    when: windowShown
    width: 200
    height: 200
    visible: true

    Component {
        id: iconComponent

        Rectangle {
            property alias icon: icon
            property int size: 24

            width: size
            height: size

            ToolIcon {
                id: icon

                anchors.fill: parent
                name: ""
                color: "black"
                accent: "red"
            }
        }
    }

    // How many points have another color than the background.
    function drawn(item: Item, edge = false): int {
        const image = grabImage(item);
        let count = 0;
        for (let y = 0; y < item.height; ++y) {
            for (let x = 0; x < item.width; ++x) {
                const isEdge = x === 0 || y === 0 || x === item.width - 1 || y === item.height - 1;
                if ((!edge || isEdge) && image.green(x, y) < 200)
                    ++count;
            }
        }
        return count;
    }

    function test_all_are_drawn_and_none_is_cut_off() {
        const item = createTemporaryObject(iconComponent, testCase, {
            size: 48
        });
        const names = item.icon.names();
        verify(names.length > 40);
        compare(new Set(names).size, names.length);
        for (const name of names) {
            item.icon.name = name;
            const count = drawn(item);
            verify(count > 100, `${name} has only ${count} points`);
            compare(drawn(item, true), 0, name);
        }
    }

    function test_unknown_names_draw_nothing() {
        const item = createTemporaryObject(iconComponent, testCase);
        item.icon.name = "nothing";
        compare(drawn(item), 0);
    }

    function test_uses_its_colors() {
        const item = createTemporaryObject(iconComponent, testCase, {
            color: "black"
        });
        item.icon.name = "insert.box";
        item.icon.color = "white";
        verify(drawn(item) < 24 * 24);
        const image = grabImage(item);
        let light = 0;
        for (let x = 0; x < 24; ++x)
            light = Math.max(light, image.green(x, 12));
        verify(light > 150, light);
    }
}

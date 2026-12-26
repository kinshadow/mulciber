import QtQuick.Controls

// A menu that is wide enough for all its texts and shortcuts.
Menu {
    contentWidth: {
        let widest = 200;
        for (let i = 0; i < count; ++i)
            widest = Math.max(widest, itemAt(i)?.implicitWidth ?? 0);
        return widest;
    }
}

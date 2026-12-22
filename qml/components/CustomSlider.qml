import QtQuick
import QtQuick.Controls

Column {
    id: root
    property string label: ""
    property real from: -100
    property real to: 100
    property real value: 0
    spacing: 2

    Label { text: root.label + "  " + Math.round(root.value); color: "#c0c0c0" }
    Slider {
        width: parent.width
        from: root.from
        to: root.to
        value: root.value
        onMoved: root.value = value
    }
}

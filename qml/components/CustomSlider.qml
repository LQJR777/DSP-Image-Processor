import QtQuick
import QtQuick.Controls

// 通用滑块控件：标签 + 数值显示 + 滑块；value 直接别名到内部 Slider，
// 便于父组件以「value 绑定 + onValueChanged 写回」的方式双向同步。
Column {
    id: root
    property string label: ""
    property real from: -100
    property real to: 100
    property real stepSize: 1
    property bool enabled: true
    property string suffix: ""
    property alias value: slider.value
    signal valueChanged(real v)
    spacing: 2

    Row {
        width: parent.width
        spacing: 4
        Label {
            width: parent.width - valueLabel.implicitWidth - 4
            text: root.label
            color: "#c8c8c8"
            font.pixelSize: 12
            elide: Text.ElideRight
        }
        Label {
            id: valueLabel
            text: Math.round(slider.value) + root.suffix
            color: "#4da6ff"
            font.pixelSize: 12
        }
    }
    Slider {
        id: slider
        width: parent.width
        from: root.from
        to: root.to
        stepSize: root.stepSize
        enabled: root.enabled
        onMoved: root.valueChanged(slider.value)
    }
}

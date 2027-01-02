import QtQuick
import QtQuick.Controls

// 通用滑块控件：标签 + 可编辑数值输入（支持 1 位小数）+ 滑块
Column {
    id: root
    property string label: ""
    property real from: -100
    property real to: 100
    property real stepSize: 0.1
    property int decimals: 1
    property string suffix: ""
    property alias value: slider.value
    signal moved(real v)
    spacing: 2

    Row {
        width: parent.width
        spacing: 4

        Label {
            width: parent.width - valueField.width
                   - (root.suffix.length > 0 ? suffixLabel.width + parent.spacing : 0)
                   - parent.spacing
            height: valueField.height
            verticalAlignment: Text.AlignVCenter
            text: root.label
            color: "#c8c8c8"
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        // 数值输入框：可直接键入具体数值（保留 1 位小数）
        TextField {
            id: valueField
            width: 58
            implicitHeight: 24
            font.pixelSize: 12
            color: "#4da6ff"
            horizontalAlignment: Text.AlignRight
            selectByMouse: true
            text: Number(slider.value).toFixed(root.decimals)
            validator: DoubleValidator {
                bottom: root.from
                top: root.to
                decimals: root.decimals
                notation: DoubleValidator.StandardNotation
            }
            onEditingFinished: {
                var v = parseFloat(text)
                if (!isNaN(v)) {
                    v = Math.max(root.from, Math.min(root.to, v))
                    var factor = Math.pow(10, root.decimals)
                    // 通过 moved 写回控制器，由控制器驱动 value 绑定同步，避免直接赋值破坏绑定
                    root.moved(Math.round(v * factor) / factor)
                }
                text = Number(slider.value).toFixed(root.decimals)
            }
            Connections {
                target: slider
                function onValueChanged() {
                    if (!valueField.activeFocus)
                        valueField.text = Number(slider.value).toFixed(root.decimals)
                }
            }
        }

        Label {
            id: suffixLabel
            visible: root.suffix.length > 0
            height: valueField.height
            verticalAlignment: Text.AlignVCenter
            text: root.suffix
            color: "#9e9e9e"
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
        onMoved: root.moved(slider.value)
    }
}

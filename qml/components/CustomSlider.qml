import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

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

    // 输入框宽度需完整容纳当前范围下最长的数值（如 "-100.0"），
    // 高度需不小于字体行高 + 控件内边距，否则文字会被上下裁切。
    FontMetrics {
        id: valueFontMetrics
        font: valueField.font
    }
    readonly property real valueFieldWidth: Math.ceil(Math.max(
        valueFontMetrics.advanceWidth(Number(root.from).toFixed(root.decimals)),
        valueFontMetrics.advanceWidth(Number(root.to).toFixed(root.decimals))
    )) + valueField.leftPadding + valueField.rightPadding + 10

    RowLayout {
        width: parent.width
        spacing: 4

        Label {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            text: root.label
            color: "#c8c8c8"
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        // 数值输入框：可直接键入具体数值（保留 1 位小数）
        TextField {
            id: valueField
            Layout.preferredWidth: root.valueFieldWidth
            Layout.preferredHeight: 30
            Layout.alignment: Qt.AlignVCenter
            font.pixelSize: 12
            color: "#4da6ff"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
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
            Layout.alignment: Qt.AlignVCenter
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

// 自研通用控件：原图/处理结果对比（左右分屏）
import QtQuick

Item {
    property url source
    property int split: width / 2

    Image {
        anchors.fill: parent
        fillMode: Image.PreserveAspectFit
        source: parent.source
        cache: false
    }
    // TODO: 叠加原图并在 split 处裁剪，实现“按住查看原图”的对比效果
}

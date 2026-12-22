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
    // TODO: 叠加原图并按 split 位置裁剪，支持左右分屏对比
}

import QtQuick

Canvas {
    id: root
    width: 280
    height: 120
    property var bins: [] // R/G/B 三个 256 级直方图数组

    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        // TODO: 根据 bins 绘制三通道直方图
    }
}

// 直方图面板：Canvas 自绘 R/G/B 三通道直方图（占位实现）
import QtQuick

Canvas {
    id: root
    width: 280
    height: 120
    property var bins: [] // 由 AppController 提供：三个长度 256 的数组
    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        // TODO: 根据 bins 绘制折线直方图
    }
}

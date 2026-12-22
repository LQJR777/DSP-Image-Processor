// 自研通用控件：色盘（占位实现）
import QtQuick

Canvas {
    id: root
    width: 160
    height: 160
    // TODO: 在 onPaint 中按 HSL 极坐标绘制色相环，并支持拖拽取色
    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        ctx.beginPath()
        ctx.arc(width / 2, height / 2, width / 2 - 2, 0, Math.PI * 2)
        ctx.strokeStyle = "#505050"
        ctx.lineWidth = 2
        ctx.stroke()
    }
}

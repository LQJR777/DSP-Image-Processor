// 曲线面板：交互式贝塞尔/样条控制点编辑器（占位实现）
import QtQuick

Canvas {
    id: root
    width: 280
    height: 280
    property var controlPoints: [] // 控制点数组，由 core 层生成 256 级 LUT
    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        ctx.strokeStyle = "#505050"
        ctx.strokeRect(0.5, 0.5, width - 1, height - 1)
        // TODO: 绘制对角基线与控制点连线
    }
}

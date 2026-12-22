import QtQuick

Canvas {
    id: root
    width: 280
    height: 280
    property var controlPoints: []

    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        ctx.strokeStyle = "#505050"
        ctx.strokeRect(0.5, 0.5, width - 1, height - 1)
        // TODO: 绘制对角基线与控制点曲线
    }
}

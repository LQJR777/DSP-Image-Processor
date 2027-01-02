import QtQuick
import QtQuick.Controls

// HSL 色相环：360 个色相扇形，拖拽取色并就近映射到八色区
Canvas {
    id: root
    width: 160
    height: 160

    property var centers: [0, 30, 60, 90, 150, 210, 270, 330]
    property var names: ["红", "橙", "黄", "绿", "青", "蓝", "紫", "品红"]
    property real selectedHue: centers[appController.colorRangeIndex]

    function hueFromPoint(px, py) {
        var dx = px - width / 2
        var dy = py - height / 2
        var ang = Math.atan2(dy, dx) * 180 / Math.PI
        return (ang + 360) % 360
    }
    function nearestIndex(h) {
        var best = 0, bd = 1e9
        for (var i = 0; i < 8; ++i) {
            var d = Math.abs(h - centers[i])
            if (d > 180) d = 360 - d
            if (d < bd) { bd = d; best = i }
        }
        return best
    }

    onPaint: {
        var ctx = getContext("2d")
        var cx = width / 2, cy = height / 2
        var r = Math.min(cx, cy) - 10
        ctx.clearRect(0, 0, width, height)
        // 色相环
        for (var h = 0; h < 360; ++h) {
            var a0 = (h - 0.5) * Math.PI / 180
            var a1 = (h + 0.5) * Math.PI / 180
            ctx.beginPath()
            ctx.moveTo(cx, cy)
            ctx.arc(cx, cy, r, a0, a1)
            ctx.closePath()
            ctx.fillStyle = Qt.hsla(h / 360, 1.0, 0.5, 1.0)
            ctx.fill()
        }
        // 内圈挖空
        ctx.beginPath()
        ctx.arc(cx, cy, r - 18, 0, Math.PI * 2)
        ctx.fillStyle = "#1a1a1a"
        ctx.fill()

        // 选中色相指示点
        var ang = selectedHue * Math.PI / 180
        ctx.beginPath()
        ctx.arc(cx + (r - 9) * Math.cos(ang), cy + (r - 9) * Math.sin(ang), 6, 0, Math.PI * 2)
        ctx.fillStyle = "#ffffff"
        ctx.fill()
        ctx.strokeStyle = "#000000"
        ctx.lineWidth = 2
        ctx.stroke()
    }

    // 选中区间变化时重绘
    Connections {
        target: appController
        function onColorChanged() { root.requestPaint() }
    }

    MouseArea {
        anchors.fill: parent
        function pick(px, py) {
            var h = root.hueFromPoint(px, py)
            appController.colorRangeIndex = root.nearestIndex(h)
        }
        onPressed: function(mouse) { pick(mouse.x, mouse.y) }
        onPositionChanged: function(mouse) { if (pressed) pick(mouse.x, mouse.y) }
    }

    // 中央显示当前区间名称
    Label {
        anchors.centerIn: parent
        text: root.names[appController.colorRangeIndex]
        color: "#ffffff"
        font.pixelSize: 14
        font.bold: true
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 曲线调整面板：RGB 主曲线 + R/G/B 单通道曲线编辑（分段线性 / 三次样条）
ColumnLayout {
    id: root
    spacing: 12

    property var channels: [
        { name: qsTr("RGB"), value: 0 },
        { name: "R", value: 1 },
        { name: "G", value: 2 },
        { name: "B", value: 3 }
    ]
    property var points: []
    property var lut: []

    function loadPoints() {
        var pts = appController.curvePoints(appController.curveChannel)
        if (pts.length < 2) pts = [{ x: 0, y: 0 }, { x: 1, y: 1 }]
        root.points = pts
        root.lut = appController.curveLUT(appController.curveChannel)
        curveCanvas.requestPaint()
    }
    function pushPoints() {
        appController.setCurvePoints(appController.curveChannel, root.points)
    }

    Connections {
        target: appController
        function onCurvesChanged() { root.loadPoints() }
    }
    Component.onCompleted: root.loadPoints()

    // 标题栏
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("曲线调整")
            color: "#ffffff"
            font.pixelSize: 15
            font.bold: true
            Layout.fillWidth: true
        }
        Button {
            text: qsTr("重置")
            flat: true
            enabled: appController.hasImage && appController.curvesActive
            onClicked: appController.resetCurves()
        }
    }

    // 启用开关
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("启用曲线")
            color: "#c8c8c8"
            font.pixelSize: 12
            Layout.fillWidth: true
        }
        Switch {
            enabled: appController.hasImage
            checked: appController.curvesEnabled
            onToggled: appController.curvesEnabled = checked
        }
    }

    // 直方图
    HistogramPanel { Layout.fillWidth: true }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    // 通道选择
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: root.channels
            delegate: Button {
                Layout.fillWidth: true
                implicitHeight: 32
                topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
                topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
                text: modelData.name
                enabled: appController.hasImage
                highlighted: appController.curveChannel === modelData.value
                onClicked: appController.curveChannel = modelData.value
            }
        }
    }

    // 插值方式
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Button {
            Layout.fillWidth: true
            implicitHeight: 30
            text: qsTr("分段线性")
            enabled: appController.hasImage
            highlighted: appController.curveMethod === 0
            onClicked: appController.curveMethod = 0
        }
        Button {
            Layout.fillWidth: true
            implicitHeight: 30
            text: qsTr("三次样条")
            enabled: appController.hasImage
            highlighted: appController.curveMethod === 1
            onClicked: appController.curveMethod = 1
        }
    }

    // 曲线编辑画布
    Canvas {
        id: curveCanvas
        Layout.fillWidth: true
        Layout.preferredHeight: 240

        function toX(nx) { return nx * width }
        function toY(ny) { return (1 - ny) * height }
        function fromX(px) { return Math.max(0, Math.min(1, px / width)) }
        function fromY(py) { return Math.max(0, Math.min(1, 1 - py / height)) }

        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)

            // 网格
            ctx.strokeStyle = "#262626"
            ctx.lineWidth = 1
            for (var i = 1; i < 4; ++i) {
                ctx.beginPath(); ctx.moveTo(i * width / 4, 0); ctx.lineTo(i * width / 4, height); ctx.stroke()
                ctx.beginPath(); ctx.moveTo(0, i * height / 4); ctx.lineTo(width, i * height / 4); ctx.stroke()
            }
            ctx.strokeRect(0.5, 0.5, width - 1, height - 1)

            // 对角线基线
            ctx.strokeStyle = "#3a3a3a"
            ctx.beginPath(); ctx.moveTo(0, height); ctx.lineTo(width, 0); ctx.stroke()

            // 曲线：优先使用 C++ 实际生效的 256 级 LUT 平滑绘制
            ctx.strokeStyle = "#4da6ff"
            ctx.lineWidth = 2
            ctx.beginPath()
            if (root.lut && root.lut.length === 256) {
                for (var m = 0; m < 256; ++m) {
                    var lx = (m / 255) * width
                    var ly = (1 - root.lut[m] / 255) * height
                    if (m === 0) ctx.moveTo(lx, ly)
                    else ctx.lineTo(lx, ly)
                }
            } else {
                for (var j = 0; j < root.points.length; ++j) {
                    var px = root.points[j].x * width
                    var py = (1 - root.points[j].y) * height
                    if (j === 0) ctx.moveTo(px, py)
                    else ctx.lineTo(px, py)
                }
            }
            ctx.stroke()

            // 控制点
            for (var k = 0; k < root.points.length; ++k) {
                var cx = root.points[k].x * width
                var cy = (1 - root.points[k].y) * height
                ctx.beginPath()
                ctx.arc(cx, cy, 5, 0, Math.PI * 2)
                ctx.fillStyle = "#ffffff"
                ctx.fill()
                ctx.strokeStyle = "#4da6ff"
                ctx.lineWidth = 2
                ctx.stroke()
            }
        }

        MouseArea {
            anchors.fill: parent
            property int dragIndex: -1

            function hit(px, py) {
                for (var i = 0; i < root.points.length; ++i) {
                    var cx = root.points[i].x * parent.width
                    var cy = (1 - root.points[i].y) * parent.height
                    var d = Math.sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy))
                    if (d < 12) return i
                }
                return -1
            }
            function addPoint(nx, ny) {
                root.points.push({ x: nx, y: ny })
                root.points.sort(function(a, b) { return a.x - b.x })
                for (var i = 0; i < root.points.length; ++i) {
                    if (Math.abs(root.points[i].x - nx) < 0.001 &&
                        Math.abs(root.points[i].y - ny) < 0.001)
                        return i
                }
                return 0
            }

            onPressed: function(mouse) {
                dragIndex = hit(mouse.x, mouse.y)
                if (dragIndex < 0) {
                    dragIndex = addPoint(curveCanvas.fromX(mouse.x), curveCanvas.fromY(mouse.y))
                }
                curveCanvas.requestPaint()
            }
            onPositionChanged: function(mouse) {
                if (!pressed || dragIndex < 0) return
                var nx = curveCanvas.fromX(mouse.x)
                var ny = curveCanvas.fromY(mouse.y)
                if (dragIndex === 0) nx = 0
                if (dragIndex === root.points.length - 1) nx = 1
                if (dragIndex > 0) nx = Math.max(root.points[dragIndex - 1].x + 0.002, nx)
                if (dragIndex < root.points.length - 1) nx = Math.min(root.points[dragIndex + 1].x - 0.002, nx)
                root.points[dragIndex].x = nx
                root.points[dragIndex].y = ny
                curveCanvas.requestPaint()
                root.pushPoints()
            }
            onReleased: {
                dragIndex = -1
                root.pushPoints()
            }
            onDoubleClicked: function(mouse) {
                var idx = hit(mouse.x, mouse.y)
                if (idx > 0 && idx < root.points.length - 1) {
                    root.points.splice(idx, 1)
                    curveCanvas.requestPaint()
                    root.pushPoints()
                }
            }
        }
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: "#777777"
        font.pixelSize: 11
        text: qsTr("在网格上拖动控制点调整曲线；双击中间点删除；横轴为输入亮度，纵轴为输出亮度。")
    }
}

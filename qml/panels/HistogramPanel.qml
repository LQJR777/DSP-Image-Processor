import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// 直方图统计面板：绘制 R/G/B 三通道直方图，并提供均衡化开关
ColumnLayout {
    id: root
    spacing: 6

    property var binsR: []
    property var binsG: []
    property var binsB: []

    function readBins() {
        binsR = appController.histogramR()
        binsG = appController.histogramG()
        binsB = appController.histogramB()
        histCanvas.requestPaint()
    }

    Connections {
        target: appController
        function onHistogramChanged() { root.readBins() }
    }
    Component.onCompleted: {
        appController.refreshHistogram()
        root.readBins()
    }

    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("直方图")
            color: "#b8b8b8"
            font.pixelSize: 12
            font.bold: true
            Layout.fillWidth: true
        }
        Button {
            text: qsTr("刷新")
            flat: true
            enabled: appController.hasImage
            onClicked: {
                appController.refreshHistogram()
                root.readBins()
            }
        }
    }

    // 图例
    RowLayout {
        Layout.fillWidth: true
        spacing: 14
        Label { text: "● R"; color: "#e53935"; font.pixelSize: 10 }
        Label { text: "● G"; color: "#43a047"; font.pixelSize: 10 }
        Label { text: "● B"; color: "#1e88e5"; font.pixelSize: 10 }
    }

    Canvas {
        id: histCanvas
        Layout.fillWidth: true
        Layout.preferredHeight: 120
        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.strokeStyle = "#2b2b2b"
            ctx.strokeRect(0.5, 0.5, width - 1, height - 1)

            function draw(bins, color, alpha) {
                var max = 1
                for (var i = 0; i < 256; ++i)
                    if (bins[i] > max) max = bins[i]
                ctx.fillStyle = color
                ctx.globalAlpha = alpha
                for (var i = 0; i < 256; ++i) {
                    var hh = bins[i] / max * (height - 4)
                    ctx.fillRect(i * width / 256, height - hh - 2,
                                 Math.max(1, width / 256), hh)
                }
            }
            draw(root.binsR, "#e53935", 0.85)
            draw(root.binsG, "#43a047", 0.85)
            draw(root.binsB, "#1e88e5", 0.85)
            ctx.globalAlpha = 1.0
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("直方图均衡化")
            color: "#c8c8c8"
            font.pixelSize: 12
            Layout.fillWidth: true
        }
        Switch {
            enabled: appController.hasImage
            checked: appController.histogramEqualize
            onToggled: appController.histogramEqualize = checked
        }
    }
}

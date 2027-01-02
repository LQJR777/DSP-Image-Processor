import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts
import "panels"
import "components"

ApplicationWindow {
    id: root
    width: 1440
    height: 900
    visible: true
    title: qsTr("DSP Image Processor")
    color: "#121212"
    Material.theme: Material.Dark
    Material.accent: "#1e88e5"
    Material.primary: "#263238"
    Material.background: "#121212"
    Material.foreground: "#f0f0f0"

    // 当前选中的功能工具索引：0=裁剪构图, 1=调色, 2=曲线, 3=细节, 4=去雾, 5=美颜, 6=文字水印
    property int activeTool: 0
    property bool compareMode: false
    property real canvasZoom: 1.0
    property real panX: 0.0
    property real panY: 0.0

    function resetViewTransform() {
        canvasZoom = 1.0
        panX = 0.0
        panY = 0.0
    }

    onActiveToolChanged: {
        // 离开裁剪面板时自动退出裁剪框叠加编辑模式
        if (activeTool !== 0 && appController.cropEditMode) {
            appController.cropEditMode = false
        }
    }

    Connections {
        target: appController
        function onErrorOccurred(message) {
            errorBannerText.text = message
            errorBanner.visible = true
            errorHideTimer.restart()
        }
    }

    Timer {
        id: errorHideTimer
        interval: 4000
        onTriggered: errorBanner.visible = false
    }

    FileDialog {
        id: openDialog
        title: qsTr("打开图像")
        nameFilters: ["图像 (*.png *.jpg *.jpeg *.bmp)"]
        onAccepted: {
            if (appController.loadImage(selectedFile)) {
                root.resetViewTransform()
            }
        }
    }

    FileDialog {
        id: saveDialog
        title: qsTr("导出图像")
        fileMode: FileDialog.SaveFile
        nameFilters: ["PNG (*.png)", "JPEG (*.jpg)"]
        onAccepted: appController.saveImage(selectedFile)
    }

    header: ToolBar {
        height: 48
        background: Rectangle { color: "#1e1e1e" }
        RowLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 12
            Label {
                text: qsTr("DSP Image Processor")
                font.pixelSize: 16
                font.bold: true
                color: "#ffffff"
            }
            Label {
                visible: appController.hasImage
                text: appController.imageWidth + " × " + appController.imageHeight + " px"
                color: "#9e9e9e"
                font.pixelSize: 12
            }
            Item { Layout.fillWidth: true }
            Button { text: qsTr("打开"); onClicked: openDialog.open() }
            Button { text: qsTr("导出"); enabled: appController.hasImage; onClicked: saveDialog.open() }
            Button { text: qsTr("撤销"); enabled: appController.canUndo; onClicked: appController.undo() }
            Button { text: qsTr("重做"); enabled: appController.canRedo; onClicked: appController.redo() }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // 左侧工具栏
        Rectangle {
            Layout.preferredWidth: 96
            Layout.fillHeight: true
            color: "#1a1a1a"
            Column {
                anchors.top: parent.top
                anchors.topMargin: 12
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8
                Repeater {
                    model: [qsTr("构图"), qsTr("调色"), qsTr("曲线"),
                            qsTr("细节"), qsTr("去雾"), qsTr("美颜"), qsTr("文字水印")]
                    delegate: AbstractButton {
                        id: toolBtn
                        width: 84
                        height: 42
                        text: modelData
                        hoverEnabled: true
                        readonly property bool isActive: root.activeTool === index
                        onClicked: {
                            root.activeTool = index
                            if (index === 0 && appController.hasImage && !appController.cropEditMode) {
                                appController.cropEditMode = true
                            }
                        }
                        background: Rectangle {
                            radius: 6
                            color: toolBtn.isActive
                                   ? "#1e88e5"
                                   : (toolBtn.down ? "#363636" : (toolBtn.hovered ? "#2c2c2c" : "#242424"))
                            border.width: toolBtn.isActive ? 0 : 1
                            border.color: "#333333"
                        }
                        contentItem: Text {
                            text: toolBtn.text
                            color: toolBtn.isActive ? "#ffffff" : "#e0e0e0"
                            font.pixelSize: 13
                            font.bold: toolBtn.isActive
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideNone
                        }
                    }
                }
            }
        }

        // 画布区域（支持滚轮缩放、拖拽平移与裁剪框坐标映射）
        Rectangle {
            id: canvasArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#0d0d0d"
            clip: true

            readonly property real availW: Math.max(1, width - 48)
            readonly property real availH: Math.max(1, height - 48)
            readonly property real srcW: Math.max(1, preview.implicitWidth)
            readonly property real srcH: Math.max(1, preview.implicitHeight)
            readonly property real baseScale: Math.min(availW / srcW, availH / srcH)
            readonly property real displayW: srcW * baseScale * root.canvasZoom
            readonly property real displayH: srcH * baseScale * root.canvasZoom
            readonly property real displayX: (width - displayW) * 0.5 + root.panX
            readonly property real displayY: (height - displayH) * 0.5 + root.panY

            // 画布空白处支持滚轮缩放与鼠标拖拽平移
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                property real lastX: 0
                property real lastY: 0

                onPressed: function(mouse) {
                    lastX = mouse.x
                    lastY = mouse.y
                }
                onPositionChanged: function(mouse) {
                    if (!pressed || !appController.hasImage) return
                    root.panX += mouse.x - lastX
                    root.panY += mouse.y - lastY
                    lastX = mouse.x
                    lastY = mouse.y
                }
                onWheel: function(wheel) {
                    if (!appController.hasImage) return
                    var factor = wheel.angleDelta.y > 0 ? 1.12 : (1.0 / 1.12)
                    root.canvasZoom = Math.max(0.25, Math.min(5.0, root.canvasZoom * factor))
                }
            }

            // 未打开图片时的引导提示
            Column {
                anchors.centerIn: parent
                spacing: 12
                visible: !appController.hasImage
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("尚未打开图像")
                    color: "#9e9e9e"
                    font.pixelSize: 18
                }
                Button {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("打开本地图像")
                    highlighted: true
                    onClicked: openDialog.open()
                }
            }

            Image {
                id: preview
                visible: appController.hasImage && !root.compareMode
                x: canvasArea.displayX
                y: canvasArea.displayY
                width: canvasArea.displayW
                height: canvasArea.displayH
                fillMode: Image.Stretch
                smooth: root.canvasZoom < 2.0
                source: appController.previewUrl
                cache: false
            }

            // 前后对比视图
            CompareView {
                visible: appController.hasImage && root.compareMode &&
                         appController.hasOriginal && preview.implicitWidth > 0
                x: canvasArea.displayX
                y: canvasArea.displayY
                width: canvasArea.displayW
                height: canvasArea.displayH
                beforeSource: appController.originalPreviewUrl
                afterSource: appController.previewUrl
            }

            // 交互式裁剪框叠加层（坐标与预览图实时对齐）
            CropOverlay {
                visible: appController.hasImage && appController.cropEditMode && preview.implicitWidth > 0
                x: canvasArea.displayX
                y: canvasArea.displayY
                width: canvasArea.displayW
                height: canvasArea.displayH
                lockedAspect: cropPanel.lockedAspect
            }

            // 文字与单点水印拖拽定位叠加层
            TextWatermarkOverlay {
                visible: appController.hasImage && root.activeTool === 6 && preview.implicitWidth > 0
                x: canvasArea.displayX
                y: canvasArea.displayY
                width: canvasArea.displayW
                height: canvasArea.displayH
                activeSubTab: watermarkPanel.activeSubTab
            }

            // 人脸检测区域可视化与微调叠加层
            FaceBeautyOverlay {
                visible: appController.hasImage && root.activeTool === 5 &&
                         appController.showFaceBoxes && preview.implicitWidth > 0
                x: canvasArea.displayX
                y: canvasArea.displayY
                width: canvasArea.displayW
                height: canvasArea.displayH
            }

            // 底部视图缩放控制栏
            Rectangle {
                visible: appController.hasImage
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 12
                anchors.horizontalCenter: parent.horizontalCenter
                height: 32
                width: zoomRow.implicitWidth + 16
                radius: 16
                color: "#cc1e1e1e"

                RowLayout {
                    id: zoomRow
                    anchors.centerIn: parent
                    spacing: 8
                    Button {
                        text: "-"
                        flat: true
                        implicitWidth: 28
                        implicitHeight: 28
                        onClicked: root.canvasZoom = Math.max(0.25, root.canvasZoom / 1.2)
                    }
                    Label {
                        text: Math.round(root.canvasZoom * 100) + "%"
                        color: "#e0e0e0"
                        font.pixelSize: 12
                    }
                    Button {
                        text: "+"
                        flat: true
                        implicitWidth: 28
                        implicitHeight: 28
                        onClicked: root.canvasZoom = Math.min(5.0, root.canvasZoom * 1.2)
                    }
                    Button {
                        text: qsTr("适应窗口")
                        flat: true
                        implicitHeight: 28
                        onClicked: root.resetViewTransform()
                    }
                    Button {
                        text: root.compareMode ? qsTr("退出对比") : qsTr("对比原图")
                        flat: true
                        implicitHeight: 28
                        enabled: appController.hasImage && appController.hasOriginal
                        onClicked: root.compareMode = !root.compareMode
                    }
                }
            }

            // 错误提示条
            Rectangle {
                id: errorBanner
                visible: false
                anchors.top: parent.top
                anchors.topMargin: 12
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width - 48, errorBannerText.implicitWidth + 28)
                height: 36
                radius: 6
                color: "#d9b71c1c"
                Label {
                    id: errorBannerText
                    anchors.centerIn: parent
                    color: "#ffffff"
                    font.pixelSize: 12
                }
            }

            // 延迟显示加载指示器（> 180ms 才出现），避免高频拖动滑块旋转时界面闪烁
            Timer {
                id: busyDelayTimer
                interval: 180
                onTriggered: busySpinner.visible = appController.busy
            }

            Connections {
                target: appController
                function onBusyChanged() {
                    if (appController.busy) {
                        busyDelayTimer.restart()
                    } else {
                        busyDelayTimer.stop()
                        busySpinner.visible = false
                    }
                }
            }

            BusyIndicator {
                id: busySpinner
                anchors.centerIn: parent
                visible: false
                running: visible
            }
        }

        // 右侧参数面板
        Rectangle {
            Layout.preferredWidth: 320
            Layout.fillHeight: true
            color: "#1a1a1a"
            ScrollView {
                id: rightScroll
                anchors.fill: parent
                anchors.margins: 12
                contentWidth: availableWidth

                StackLayout {
                    width: rightScroll.availableWidth
                    currentIndex: root.activeTool

                    // 0: 构图与几何变换
                    CropPanel {
                        id: cropPanel
                        Layout.fillWidth: true
                    }

                    // 1: 光影与色彩调节
                    ToneColorPanel {
                        Layout.fillWidth: true
                    }

                    // 2: 曲线
                    CurvesPanel {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 280
                    }

                    // 3: 细节处理（平滑滤波与锐化增强）
                    DetailPanel {
                        Layout.fillWidth: true
                    }

                    // 4: 图像去雾
                    DehazePanel { Layout.fillWidth: true }

                    // 5: 人脸美颜
                    BeautyPanel { Layout.fillWidth: true }

                    // 6: 文字工具与可见水印
                    WatermarkPanel {
                        id: watermarkPanel
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }
}

// ============================================================================
//  Main.qml —— 主窗口布局：顶栏、左侧工具栏、中间画布、右侧参数面板
// ============================================================================
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: root
    width: 1440
    height: 900
    visible: true
    title: qsTr("数字信号与图像处理 · 图像处理工具")
    color: "#121212"

    // 打开 / 导出文件对话框
    FileDialog {
        id: openDialog
        title: qsTr("打开图像")
        nameFilters: ["图像 (*.png *.jpg *.jpeg *.bmp)"]
        onAccepted: appController.loadImage(selectedFile)
    }
    FileDialog {
        id: saveDialog
        title: qsTr("导出图像")
        fileMode: FileDialog.SaveFile
        nameFilters: ["PNG (*.png)", "JPEG (*.jpg)"]
        onAccepted: appController.saveImage(selectedFile)
    }

    // 顶栏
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
            Item { Layout.fillWidth: true }
            Button { text: qsTr("打开"); onClicked: openDialog.open() }
            Button { text: qsTr("导出"); onClicked: saveDialog.open() }
            Button { text: qsTr("撤销") }
            Button { text: qsTr("重做") }
        }
    }

    // 主内容：左工具栏 + 中间画布 + 右侧面板
    RowLayout {
        anchors.fill: parent
        spacing: 0

        // 左侧工具栏
        Rectangle {
            Layout.preferredWidth: 88
            Layout.fillHeight: true
            color: "#1a1a1a"
            Column {
                anchors.top: parent.top
                anchors.topMargin: 12
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8
                Repeater {
                    model: [qsTr("裁剪"), qsTr("调色"), qsTr("曲线"),
                            qsTr("细节"), qsTr("去雾"), qsTr("美颜")]
                    delegate: Button {
                        width: 72
                        height: 44
                        text: modelData
                    }
                }
            }
        }

        // 中间画布
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#0d0d0d"
            Image {
                id: preview
                anchors.centerIn: parent
                width: Math.min(parent.width - 24, implicitWidth)
                height: Math.min(parent.height - 24, implicitHeight)
                fillMode: Image.PreserveAspectFit
                source: appController.previewUrl
                cache: false
            }
            BusyIndicator {
                anchors.centerIn: parent
                running: appController.busy
            }
        }

        // 右侧参数面板
        Rectangle {
            Layout.preferredWidth: 320
            Layout.fillHeight: true
            color: "#1a1a1a"
            ScrollView {
                anchors.fill: parent
                anchors.margins: 12
                Column {
                    width: parent.width
                    spacing: 12
                    Label { text: qsTr("光影"); color: "#e0e0e0"; font.bold: true }
                    Slider {
                        width: parent.width
                        from: -100; to: 100
                        value: appController.brightness
                        onMoved: appController.brightness = value
                    }
                    Slider {
                        width: parent.width
                        from: -100; to: 100
                        value: appController.contrast
                        onMoved: appController.contrast = value
                    }
                }
            }
        }
    }
}

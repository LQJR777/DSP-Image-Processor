import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    spacing: 12

    component PanelButton: AbstractButton {
        id: btn
        property bool active: false
        property int labelPixelSize: 12
        implicitHeight: 32
        implicitWidth: Math.max(40, btnText.implicitWidth + 16)
        hoverEnabled: true

        background: Rectangle {
            radius: 5
            color: !btn.enabled
                   ? "#202020"
                   : (btn.active
                      ? (btn.down ? "#1565c0" : (btn.hovered ? "#2196f3" : "#1e88e5"))
                      : (btn.down ? "#424242" : (btn.hovered ? "#363636" : "#2a2a2a")))
            border.width: btn.active ? 0 : 1
            border.color: !btn.enabled ? "#2a2a2a" : "#3e3e3e"
        }

        contentItem: Text {
            id: btnText
            text: btn.text
            color: !btn.enabled ? "#666666" : (btn.active ? "#ffffff" : "#f0f0f0")
            font.pixelSize: btn.labelPixelSize
            font.bold: btn.active
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideNone
        }
    }

    // 标题栏
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("人脸美颜")
            color: "#ffffff"
            font.pixelSize: 15
            font.bold: true
            Layout.fillWidth: true
        }
        PanelButton {
            text: qsTr("重置")
            implicitHeight: 28
            enabled: appController.hasImage
            onClicked: appController.resetBeauty()
        }
    }

    // 总开关
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("启用局部美颜")
            color: "#e0e0e0"
            font.pixelSize: 13
            Layout.fillWidth: true
        }
        Switch {
            enabled: appController.hasImage
            checked: appController.beautyEnabled
            onToggled: appController.beautyEnabled = checked
        }
    }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    // 一、人脸检测区
    Label {
        text: qsTr("人脸区域检测")
        color: "#b8b8b8"
        font.pixelSize: 12
        font.bold: true
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: statusRow.implicitHeight + 16
        radius: 6
        color: appController.faceDetecting
               ? "#1a2b3c"
               : (appController.faceCount > 0 ? "#1b2e1e" : "#252525")
        border.width: 1
        border.color: appController.faceDetecting
                      ? "#4da6ff"
                      : (appController.faceCount > 0 ? "#4caf50" : "#3a3a3a")

        RowLayout {
            id: statusRow
            anchors.fill: parent
            anchors.margins: 8
            spacing: 8

            Rectangle {
                width: 8; height: 8; radius: 4
                color: appController.faceDetecting
                       ? "#4da6ff"
                       : (appController.faceCount > 0 ? "#66bb6a" : "#ffa726")
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: "#eaeaea"
                font.pixelSize: 12
                text: appController.hasImage ? appController.faceDetectStatus : qsTr("请先打开一张人像图片")
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        PanelButton {
            Layout.fillWidth: true
            implicitHeight: 34
            text: appController.faceDetecting ? qsTr("检测中...") : qsTr("自动检测人脸")
            active: appController.hasImage && !appController.faceDetecting
            enabled: appController.hasImage && !appController.faceDetecting
            onClicked: appController.detectFacesNow()
        }
        PanelButton {
            Layout.fillWidth: true
            implicitHeight: 34
            text: qsTr("手动添加人脸区")
            enabled: appController.hasImage
            onClicked: appController.addManualFaceRegion()
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("画布显示人脸区域框")
            color: "#c8c8c8"
            font.pixelSize: 12
            Layout.fillWidth: true
        }
        Switch {
            enabled: appController.hasImage
            checked: appController.showFaceBoxes
            onToggled: appController.showFaceBoxes = checked
        }
    }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    // 二、局部美颜参数（仅作用于检测到的人脸掩码内）
    Label {
        text: qsTr("美颜调节（仅作用于人脸区域）")
        color: "#b8b8b8"
        font.pixelSize: 12
        font.bold: true
    }

    // 磨皮（双边滤波）
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2
        RowLayout {
            Layout.fillWidth: true
            Label { text: qsTr("保边磨皮（双边滤波）"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
            Label { text: Math.round(appController.beautySmooth) + "%"; color: "#4da6ff"; font.pixelSize: 12 }
        }
        Slider {
            Layout.fillWidth: true
            from: 0; to: 100; stepSize: 1; live: true
            enabled: appController.hasImage
            value: appController.beautySmooth
            onMoved: appController.beautySmooth = Math.round(value)
        }
    }

    // 自然美白（对数提亮）
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2
        RowLayout {
            Layout.fillWidth: true
            Label { text: qsTr("自然美白（对数曲线）"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
            Label { text: Math.round(appController.beautyWhitening) + "%"; color: "#4da6ff"; font.pixelSize: 12 }
        }
        Slider {
            Layout.fillWidth: true
            from: 0; to: 100; stepSize: 1; live: true
            enabled: appController.hasImage
            value: appController.beautyWhitening
            onMoved: appController.beautyWhitening = Math.round(value)
        }
    }

    // 红润度（YCbCr Cr 微调）
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2
        RowLayout {
            Layout.fillWidth: true
            Label { text: qsTr("自然红润（YCbCr）"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
            Label { text: Math.round(appController.beautyRosy) + "%"; color: "#4da6ff"; font.pixelSize: 12 }
        }
        Slider {
            Layout.fillWidth: true
            from: 0; to: 100; stepSize: 1; live: true
            enabled: appController.hasImage
            value: appController.beautyRosy
            onMoved: appController.beautyRosy = Math.round(value)
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("肤色权重保护五官/头发")
            color: "#c8c8c8"
            font.pixelSize: 12
            Layout.fillWidth: true
        }
        Switch {
            enabled: appController.hasImage
            checked: appController.beautyUseSkinMask
            onToggled: appController.beautyUseSkinMask = checked
        }
    }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: "#848484"
        font.pixelSize: 11
        text: qsTr("算法：纯 C++ 手写 Viola-Jones 积分图 Haar 级联检测 + 高斯羽化椭圆/肤色掩码 + 局部保边双边滤波，严格保证背景与非人脸像素零改动。可在画布上直接拖动或缩放绿色人脸框微调。")
    }
}

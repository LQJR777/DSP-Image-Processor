import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

// 光影与色彩调节面板：亮度/曝光/对比度 LUT、饱和度/色温/色调、HSL 八色区分色
ColumnLayout {
    id: root
    spacing: 12

    property var rangeNames: ["红", "橙", "黄", "绿", "青", "蓝", "紫", "品红"]

    // 标题栏
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("光影与色彩")
            color: "#ffffff"
            font.pixelSize: 15
            font.bold: true
            Layout.fillWidth: true
        }
        Button {
            text: qsTr("重置")
            flat: true
            enabled: appController.hasImage && (appController.toneActive || appController.colorActive)
            onClicked: {
                appController.resetTone()
                appController.resetColor()
            }
        }
    }

    // 一、光影调色
    CollapsiblePanel {
        Layout.fillWidth: true
        title: qsTr("光影调色")

        CustomSlider {
            width: parent.width
            label: qsTr("亮度")
            from: -100; to: 100
            enabled: appController.hasImage
            value: appController.brightness
            onValueChanged: appController.brightness = value
        }
        CustomSlider {
            width: parent.width
            label: qsTr("曝光")
            from: -100; to: 100
            enabled: appController.hasImage
            value: appController.exposure
            onValueChanged: appController.exposure = value
        }
        CustomSlider {
            width: parent.width
            label: qsTr("对比度")
            from: -100; to: 100
            enabled: appController.hasImage
            value: appController.contrast
            onValueChanged: appController.contrast = value
        }
    }

    // 二、色彩调节
    CollapsiblePanel {
        Layout.fillWidth: true
        title: qsTr("色彩调节")

        CustomSlider {
            width: parent.width
            label: qsTr("饱和度")
            from: -100; to: 100
            enabled: appController.hasImage
            value: appController.saturation
            onValueChanged: appController.saturation = value
        }
        CustomSlider {
            width: parent.width
            label: qsTr("色温")
            from: -100; to: 100
            enabled: appController.hasImage
            value: appController.temperature
            onValueChanged: appController.temperature = value
        }
        CustomSlider {
            width: parent.width
            label: qsTr("色调")
            from: -100; to: 100
            enabled: appController.hasImage
            value: appController.tint
            onValueChanged: appController.tint = value
        }
    }

    // 三、HSL 分色
    CollapsiblePanel {
        Layout.fillWidth: true
        title: qsTr("HSL 分色")

        ColorWheel { anchors.horizontalCenter: parent.horizontalCenter }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            color: "#9e9e9e"
            font.pixelSize: 11
            text: qsTr("当前色相区间：%1").arg(root.rangeNames[appController.colorRangeIndex])
        }

        CustomSlider {
            width: parent.width
            label: qsTr("色相偏移")
            from: -30; to: 30
            suffix: "°"
            enabled: appController.hasImage
            value: appController.rangeHueShift
            onValueChanged: appController.rangeHueShift = value
        }
        CustomSlider {
            width: parent.width
            label: qsTr("区间饱和度")
            from: -100; to: 100
            suffix: "%"
            enabled: appController.hasImage
            value: appController.rangeSaturation
            onValueChanged: appController.rangeSaturation = value
        }
        CustomSlider {
            width: parent.width
            label: qsTr("区间明度")
            from: -100; to: 100
            suffix: "%"
            enabled: appController.hasImage
            value: appController.rangeLuminance
            onValueChanged: appController.rangeLuminance = value
        }
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: "#777777"
        font.pixelSize: 11
        text: qsTr("光影采用 256 级 LUT 查表；曲线与直方图均衡见「曲线」面板。执行顺序：光影 LUT → 色彩 → 细节 → 去雾。")
    }
}

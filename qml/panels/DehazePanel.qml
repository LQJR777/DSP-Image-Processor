import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

// 图像去雾面板：暗通道先验 + 导向滤波，强度调节
ColumnLayout {
    id: root
    spacing: 12

    // 标题栏
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("图像去雾")
            color: "#ffffff"
            font.pixelSize: 15
            font.bold: true
            Layout.fillWidth: true
        }
        Button {
            text: qsTr("重置")
            flat: true
            enabled: appController.hasImage && appController.dehazeActive
            onClicked: appController.resetDehaze()
        }
    }

    CustomSlider {
        Layout.fillWidth: true
        label: qsTr("去雾强度")
        from: 0; to: 100
        suffix: "%"
        enabled: appController.hasImage
        value: appController.dehazeStrength
        onValueChanged: appController.dehazeStrength = value
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: "#848484"
        font.pixelSize: 11
        text: qsTr("算法：暗通道先验估计透射率，导向滤波优化，按大气散射模型 I = J·t + A·(1−t) 反解恢复无雾图像。耗时算法在后台线程执行。")
    }
}

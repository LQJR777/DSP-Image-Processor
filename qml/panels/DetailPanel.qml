import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    spacing: 14

    readonly property var smoothModes: [
        { name: qsTr("关闭"),     value: 0 },
        { name: qsTr("高斯滤波"), value: 1 },
        { name: qsTr("均值滤波"), value: 2 }
    ]

    readonly property var sharpenModes: [
        { name: qsTr("关闭"),         value: 0 },
        { name: qsTr("USM 锐化"),     value: 1 },
        { name: qsTr("拉普拉斯 4邻域"), value: 2 },
        { name: qsTr("拉普拉斯 8邻域"), value: 3 }
    ]

    readonly property var borderModes: [
        { name: qsTr("边缘延伸"), value: 0 },
        { name: qsTr("镜像填充"), value: 1 },
        { name: qsTr("越界补零"), value: 2 }
    ]

    function gaussianKernelSize(sigma) {
        return 2 * Math.max(1, Math.ceil(3.0 * sigma)) + 1
    }

    function sharpenHint(method) {
        if (method === 1) return qsTr("公式：I + α·(I − Gσ*I)，|diff| ≥ T 时增强边缘")
        if (method === 2) return qsTr("4 邻域二阶差分：I − α·(上+下+左+右 − 4·中)")
        if (method === 3) return qsTr("8 邻域各向同性差分：I − α·(Σ周围8点 − 8·中)")
        return ""
    }

    // 标题
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("细节处理")
            color: "#ffffff"
            font.pixelSize: 15
            font.bold: true
            Layout.fillWidth: true
        }
        Button {
            text: qsTr("重置")
            flat: true
            enabled: appController.hasImage && appController.detailActive
            onClicked: appController.resetDetail()
        }
    }

    // 一、平滑滤波（可分离高斯 / 滑动窗口均值）
    Label {
        text: qsTr("平滑滤波")
        color: "#b8b8b8"
        font.pixelSize: 12
        font.bold: true
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: root.smoothModes
            delegate: Button {
                Layout.fillWidth: true
                implicitHeight: 34
                topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
                topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
                text: modelData.name
                enabled: appController.hasImage
                highlighted: appController.smoothMethod === modelData.value
                onClicked: appController.smoothMethod = modelData.value
            }
        }
    }

    // 高斯参数
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        visible: appController.smoothMethod === 1

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("高斯标准差 σ")
                color: "#c8c8c8"
                font.pixelSize: 12
                Layout.fillWidth: true
            }
            Label {
                text: appController.gaussianSigma.toFixed(1)
                      + "  (" + root.gaussianKernelSize(appController.gaussianSigma)
                      + "×" + root.gaussianKernelSize(appController.gaussianSigma) + ")"
                color: "#4da6ff"
                font.pixelSize: 12
            }
        }
        Slider {
            Layout.fillWidth: true
            from: 0.1
            to: 10.0
            stepSize: 0.1
            live: true
            enabled: appController.hasImage
            value: appController.gaussianSigma
            onMoved: appController.gaussianSigma = Math.round(value * 10.0) / 10.0
        }
    }

    // 均值参数
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        visible: appController.smoothMethod === 2

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("滤波半径 r")
                color: "#c8c8c8"
                font.pixelSize: 12
                Layout.fillWidth: true
            }
            Label {
                text: appController.boxRadius
                      + "  (" + (2 * appController.boxRadius + 1)
                      + "×" + (2 * appController.boxRadius + 1) + ")"
                color: "#4da6ff"
                font.pixelSize: 12
            }
        }
        Slider {
            Layout.fillWidth: true
            from: 1
            to: 20
            stepSize: 1
            live: true
            enabled: appController.hasImage
            value: appController.boxRadius
            onMoved: appController.boxRadius = Math.round(value)
        }
    }

    // 平滑混合强度
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        visible: appController.smoothMethod !== 0

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("混合强度")
                color: "#c8c8c8"
                font.pixelSize: 12
                Layout.fillWidth: true
            }
            Label {
                text: Math.round(appController.smoothStrength) + "%"
                color: "#4da6ff"
                font.pixelSize: 12
            }
        }
        Slider {
            Layout.fillWidth: true
            from: 0
            to: 100
            stepSize: 1
            live: true
            enabled: appController.hasImage
            value: appController.smoothStrength
            onMoved: appController.smoothStrength = Math.round(value)
        }
    }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    // 二、锐化增强（USM / 拉普拉斯）
    Label {
        text: qsTr("锐化增强")
        color: "#b8b8b8"
        font.pixelSize: 12
        font.bold: true
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        rowSpacing: 6
        columnSpacing: 6
        Repeater {
            model: root.sharpenModes
            delegate: Button {
                Layout.fillWidth: true
                implicitHeight: 34
                topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
                topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
                text: modelData.name
                enabled: appController.hasImage
                highlighted: appController.sharpenMethod === modelData.value
                onClicked: appController.sharpenMethod = modelData.value
            }
        }
    }

    // 锐化强度
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4
        visible: appController.sharpenMethod !== 0

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("锐化强度")
                color: "#c8c8c8"
                font.pixelSize: 12
                Layout.fillWidth: true
            }
            Label {
                text: Math.round(appController.sharpenAmount) + "%"
                color: "#4da6ff"
                font.pixelSize: 12
            }
        }
        Slider {
            Layout.fillWidth: true
            from: 0
            to: 100
            stepSize: 1
            live: true
            enabled: appController.hasImage
            value: appController.sharpenAmount
            onMoved: appController.sharpenAmount = Math.round(value)
        }
    }

    // USM 专属参数
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 8
        visible: appController.sharpenMethod === 1

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("USM 半径 σ")
                    color: "#c8c8c8"
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }
                Label {
                    text: appController.usmRadius.toFixed(1)
                    color: "#4da6ff"
                    font.pixelSize: 12
                }
            }
            Slider {
                Layout.fillWidth: true
                from: 0.3
                to: 8.0
                stepSize: 0.1
                live: true
                enabled: appController.hasImage
                value: appController.usmRadius
                onMoved: appController.usmRadius = Math.round(value * 10.0) / 10.0
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("噪声阈值 T")
                    color: "#c8c8c8"
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }
                Label {
                    text: appController.usmThreshold
                    color: "#4da6ff"
                    font.pixelSize: 12
                }
            }
            Slider {
                Layout.fillWidth: true
                from: 0
                to: 64
                stepSize: 1
                live: true
                enabled: appController.hasImage
                value: appController.usmThreshold
                onMoved: appController.usmThreshold = Math.round(value)
            }
        }
    }

    Label {
        Layout.fillWidth: true
        visible: appController.sharpenMethod !== 0
        wrapMode: Text.WordWrap
        color: "#8a8a8a"
        font.pixelSize: 11
        text: root.sharpenHint(appController.sharpenMethod)
    }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    // 三、边界填充策略
    Label {
        text: qsTr("边界填充策略")
        color: "#b8b8b8"
        font.pixelSize: 12
        font.bold: true
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: root.borderModes
            delegate: Button {
                Layout.fillWidth: true
                implicitHeight: 32
                topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
                topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
                text: modelData.name
                enabled: appController.hasImage
                highlighted: appController.detailBorderMode === modelData.value
                onClicked: appController.detailBorderMode = modelData.value
            }
        }
    }

    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: "#777777"
        font.pixelSize: 11
        text: qsTr("执行顺序：平滑降噪 → 锐化增强（仅处理 RGB，保留 Alpha）")
    }
}

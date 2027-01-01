import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    spacing: 14

    // 与 Main.qml / CropOverlay.qml 共享当前锁定的宽高比（0 表示自由比例）
    property real lockedAspect: 0.0
    property int selectedRatioIndex: 0
    // 任意角滑块范围模式：false=全周 [-180°, +180°]，true=精调 [fineCenter-15°, fineCenter+15°]
    property bool fineAngleMode: false
    property real fineCenter: 0.0

    function setAngleRounded(deg) {
        var clamped = Math.max(-180.0, Math.min(180.0, deg))
        var rounded = Math.round(clamped * 10.0) / 10.0
        if (Math.abs(rounded) < 1e-6) rounded = 0.0
        appController.freeAngle = rounded
        if (fineAngleMode && (rounded < fineCenter - 15.0 || rounded > fineCenter + 15.0)) {
            fineCenter = Math.max(-165.0, Math.min(165.0, rounded))
        }
    }

    function nudgeAngle(delta) {
        setAngleRounded(appController.freeAngle + delta)
    }

    readonly property var ratioPresets: [
        { name: qsTr("自由"), ratio: 0.0 },
        { name: qsTr("原图"), ratio: -1.0 },
        { name: "1:1",  ratio: 1.0 },
        { name: "4:3",  ratio: 4.0 / 3.0 },
        { name: "3:4",  ratio: 3.0 / 4.0 },
        { name: "16:9", ratio: 16.0 / 9.0 },
        { name: "9:16", ratio: 9.0 / 16.0 },
        { name: "3:2",  ratio: 3.0 / 2.0 }
    ]

    function selectRatioPreset(index) {
        selectedRatioIndex = index
        var preset = ratioPresets[index]
        if (preset.ratio === 0.0) {
            lockedAspect = 0.0
            if (appController.hasImage && !appController.cropEditMode) {
                appController.cropEditMode = true
            }
        } else if (preset.ratio < 0.0) {
            // 原图比例：按当前旋转后画布的原始宽高比锁定
            var origAspect = (appController.preCropHeight > 0)
                             ? (appController.preCropWidth / appController.preCropHeight)
                             : 0.0
            lockedAspect = origAspect
            if (appController.hasImage) {
                appController.setCropAspectRatio(origAspect)
            }
        } else {
            lockedAspect = preset.ratio
            if (appController.hasImage) {
                appController.setCropAspectRatio(preset.ratio)
            }
        }
    }

    // 标题
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("构图与几何变换")
            color: "#ffffff"
            font.pixelSize: 15
            font.bold: true
            Layout.fillWidth: true
        }
        Button {
            text: qsTr("重置")
            flat: true
            enabled: appController.hasImage
            onClicked: {
                selectedRatioIndex = 0
                lockedAspect = 0.0
                fineAngleMode = false
                fineCenter = 0.0
                appController.resetGeometry()
            }
        }
    }

    // 一、90° 无损旋转与镜像翻转
    Label {
        text: qsTr("无损旋转与翻转")
        color: "#b8b8b8"
        font.pixelSize: 12
        font.bold: true
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        rowSpacing: 8
        columnSpacing: 8

        Button {
            Layout.fillWidth: true
            text: qsTr("逆时针 90°")
            enabled: appController.hasImage
            onClicked: appController.rotateLeft90()
        }
        Button {
            Layout.fillWidth: true
            text: qsTr("顺时针 90°")
            enabled: appController.hasImage
            onClicked: appController.rotateRight90()
        }
        Button {
            Layout.fillWidth: true
            text: qsTr("水平翻转")
            checkable: true
            checked: appController.flipHorizontal
            enabled: appController.hasImage
            onClicked: appController.toggleFlipHorizontal()
        }
        Button {
            Layout.fillWidth: true
            text: qsTr("垂直翻转")
            checkable: true
            checked: appController.flipVertical
            enabled: appController.hasImage
            onClicked: appController.toggleFlipVertical()
        }
    }

    Label {
        Layout.fillWidth: true
        color: "#8a8a8a"
        font.pixelSize: 11
        text: qsTr("当前 90° 旋转：%1°   水平翻转：%2   垂直翻转：%3")
              .arg(appController.quarterTurns * 90)
              .arg(appController.flipHorizontal ? qsTr("开") : qsTr("关"))
              .arg(appController.flipVertical ? qsTr("开") : qsTr("关"))
    }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    // 二、任意角度旋转（反向映射 + 双线性插值，全周 -180°~+180°，最小步进 0.1°）
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        Label {
            text: qsTr("任意角度旋转")
            color: "#b8b8b8"
            font.pixelSize: 12
            font.bold: true
            Layout.fillWidth: true
        }
        Button {
            text: root.fineAngleMode ? qsTr("精调 ±15°") : qsTr("全周 ±180°")
            flat: true
            implicitHeight: 28
            topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
            topPadding: 0; bottomPadding: 0; leftPadding: 6; rightPadding: 6
            enabled: appController.hasImage
            onClicked: {
                root.fineAngleMode = !root.fineAngleMode
                if (root.fineAngleMode) {
                    root.fineCenter = Math.max(-165.0, Math.min(165.0, appController.freeAngle))
                }
            }
        }
        Button {
            text: qsTr("归零")
            flat: true
            implicitHeight: 28
            topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
            topPadding: 0; bottomPadding: 0; leftPadding: 6; rightPadding: 6
            enabled: appController.hasImage && Math.abs(appController.freeAngle) > 1e-4
            onClicked: {
                root.fineCenter = 0.0
                appController.freeAngle = 0.0
            }
        }
    }

    Slider {
        id: angleSlider
        Layout.fillWidth: true
        from: root.fineAngleMode ? (root.fineCenter - 15.0) : -180.0
        to: root.fineAngleMode ? (root.fineCenter + 15.0) : 180.0
        stepSize: 0.1
        live: true
        enabled: appController.hasImage
        value: Math.max(from, Math.min(to, appController.freeAngle))
        onMoved: root.setAngleRounded(value)
    }

    RowLayout {
        Layout.fillWidth: true
        Label { text: angleSlider.from.toFixed(0) + "°"; color: "#777777"; font.pixelSize: 11 }
        Item { Layout.fillWidth: true }
        Label {
            text: ((angleSlider.from + angleSlider.to) * 0.5).toFixed(0) + "°"
            color: "#777777"
            font.pixelSize: 11
        }
        Item { Layout.fillWidth: true }
        Label { text: (angleSlider.to > 0 ? "+" : "") + angleSlider.to.toFixed(0) + "°"; color: "#777777"; font.pixelSize: 11 }
    }

    // 0.1° / 1° 精调步进与精确角度输入框
    RowLayout {
        Layout.fillWidth: true
        spacing: 4

        Button {
            text: "-1°"
            implicitWidth: 40
            implicitHeight: 30
            topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
            topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
            autoRepeat: true
            autoRepeatDelay: 260
            autoRepeatInterval: 45
            enabled: appController.hasImage
            onClicked: root.nudgeAngle(-1.0)
        }
        Button {
            text: "-0.1°"
            implicitWidth: 46
            implicitHeight: 30
            topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
            topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
            autoRepeat: true
            autoRepeatDelay: 260
            autoRepeatInterval: 45
            enabled: appController.hasImage
            onClicked: root.nudgeAngle(-0.1)
        }
        TextField {
            id: angleInput
            Layout.fillWidth: true
            implicitHeight: 30
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: 12
            color: "#4da6ff"
            enabled: appController.hasImage
            selectByMouse: true
            text: appController.freeAngle.toFixed(1)
            validator: DoubleValidator {
                bottom: -180.0
                top: 180.0
                decimals: 1
                notation: DoubleValidator.StandardNotation
            }
            Connections {
                target: appController
                function onGeometryChanged() {
                    if (!angleInput.activeFocus) {
                        angleInput.text = appController.freeAngle.toFixed(1)
                    }
                }
            }
            onEditingFinished: {
                var parsed = parseFloat(text)
                if (!isNaN(parsed)) {
                    root.setAngleRounded(parsed)
                }
                text = appController.freeAngle.toFixed(1)
                focus = false
            }
        }
        Label {
            text: "°"
            color: "#9e9e9e"
            font.pixelSize: 12
        }
        Button {
            text: "+0.1°"
            implicitWidth: 46
            implicitHeight: 30
            topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
            topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
            autoRepeat: true
            autoRepeatDelay: 260
            autoRepeatInterval: 45
            enabled: appController.hasImage
            onClicked: root.nudgeAngle(0.1)
        }
        Button {
            text: "+1°"
            implicitWidth: 40
            implicitHeight: 30
            topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
            topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
            autoRepeat: true
            autoRepeatDelay: 260
            autoRepeatInterval: 45
            enabled: appController.hasImage
            onClicked: root.nudgeAngle(1.0)
        }
    }

    CheckBox {
        Layout.fillWidth: true
        text: qsTr("扩展画布（完整保留图像四角）")
        enabled: appController.hasImage
        checked: appController.expandCanvas
        onToggled: appController.expandCanvas = checked
    }

    CheckBox {
        Layout.fillWidth: true
        text: qsTr("旋转后自动裁切黑边")
        enabled: appController.hasImage
        checked: appController.autoCropAfterRotate
        onToggled: appController.autoCropAfterRotate = checked
    }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    // 三、矩形 ROI 裁剪与比例锁定
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("裁剪比例")
            color: "#b8b8b8"
            font.pixelSize: 12
            font.bold: true
            Layout.fillWidth: true
        }
        Label {
            visible: appController.hasImage
            color: "#8a8a8a"
            font.pixelSize: 11
            text: Math.max(1, Math.round(appController.cropW * appController.preCropWidth))
                  + " × "
                  + Math.max(1, Math.round(appController.cropH * appController.preCropHeight))
                  + " px"
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 4
        rowSpacing: 6
        columnSpacing: 6

        Repeater {
            model: root.ratioPresets
            delegate: Button {
                Layout.fillWidth: true
                implicitHeight: 34
                topInset: 0; bottomInset: 0; leftInset: 0; rightInset: 0
                topPadding: 0; bottomPadding: 0; leftPadding: 4; rightPadding: 4
                text: modelData.name
                enabled: appController.hasImage
                highlighted: root.selectedRatioIndex === index
                onClicked: root.selectRatioPreset(index)
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        Button {
            Layout.fillWidth: true
            text: appController.cropEditMode ? qsTr("取消框选") : qsTr("编辑裁剪框")
            enabled: appController.hasImage
            onClicked: appController.cropEditMode = !appController.cropEditMode
        }

        Button {
            Layout.fillWidth: true
            text: qsTr("应用裁剪")
            highlighted: true
            enabled: appController.hasImage && appController.cropEditMode
            onClicked: appController.applyCrop()
        }
    }

    Button {
        Layout.fillWidth: true
        text: qsTr("清除当前裁剪")
        visible: appController.cropApplied
        enabled: appController.hasImage
        onClicked: {
            selectedRatioIndex = 0
            lockedAspect = 0.0
            appController.clearCrop()
        }
    }
}

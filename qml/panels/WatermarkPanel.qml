import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

ColumnLayout {
    id: root
    spacing: 12

    // 0 = 文字工具, 1 = 可见水印（与 TextWatermarkOverlay.qml 联动）
    property int activeSubTab: 0
    property bool syncingText: false

    readonly property var colorPresets: [
        "#ffffff", "#111111", "#ff5252", "#ffab40",
        "#ffd740", "#69f0ae", "#4da6ff", "#ce93d8"
    ]

    readonly property var anglePresets: [-45, -30, 0, 30]

    readonly property var anchorPresets: [
        { label: qsTr("左上"), x: 0.15, y: 0.15 },
        { label: qsTr("中上"), x: 0.50, y: 0.15 },
        { label: qsTr("右上"), x: 0.85, y: 0.15 },
        { label: qsTr("左中"), x: 0.15, y: 0.50 },
        { label: qsTr("正中"), x: 0.50, y: 0.50 },
        { label: qsTr("右中"), x: 0.85, y: 0.50 },
        { label: qsTr("左下"), x: 0.15, y: 0.85 },
        { label: qsTr("中下"), x: 0.50, y: 0.85 },
        { label: qsTr("右下"), x: 0.85, y: 0.85 }
    ]

    // 高对比深色紧凑按钮组件：消除 Material 默认大内边距导致的文字裁切或隐身
    component PanelButton: AbstractButton {
        id: btn
        property bool active: false
        property bool danger: false
        property int labelPixelSize: 12
        implicitHeight: 32
        implicitWidth: Math.max(36, btnText.implicitWidth + 16)
        hoverEnabled: true

        background: Rectangle {
            radius: 5
            color: !btn.enabled
                   ? "#202020"
                   : (btn.active
                      ? (btn.down ? "#1565c0" : (btn.hovered ? "#2196f3" : "#1e88e5"))
                      : (btn.danger
                         ? (btn.down ? "#7f2424" : (btn.hovered ? "#5c2626" : "#3a2222"))
                         : (btn.down ? "#424242" : (btn.hovered ? "#363636" : "#2a2a2a"))))
            border.width: btn.active ? 0 : 1
            border.color: !btn.enabled ? "#2a2a2a" : (btn.danger ? "#6d3232" : "#3e3e3e")
        }

        contentItem: Text {
            id: btnText
            text: btn.text
            color: !btn.enabled
                   ? "#666666"
                   : (btn.active ? "#ffffff" : (btn.danger ? "#ff9e96" : "#f0f0f0"))
            font.pixelSize: btn.labelPixelSize
            font.bold: btn.active
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideNone
        }
    }

    function syncTextAreaFromModel() {
        syncingText = true
        textInputArea.text = appController.textContent
        syncingText = false
    }

    Connections {
        target: appController
        function onSelectedTextChanged() { root.syncTextAreaFromModel() }
        function onTextLayerListChanged() { root.syncTextAreaFromModel() }
    }

    ColorDialog {
        id: textColorDialog
        title: qsTr("选择文字颜色")
        selectedColor: appController.textColor
        onAccepted: appController.textColor = selectedColor
    }

    ColorDialog {
        id: wmColorDialog
        title: qsTr("选择水印颜色")
        selectedColor: appController.wmColor
        onAccepted: appController.wmColor = selectedColor
    }

    FileDialog {
        id: iconFileDialog
        title: qsTr("选择水印图标")
        nameFilters: ["图像 (*.png *.jpg *.jpeg *.bmp)"]
        onAccepted: appController.loadWatermarkIcon(selectedFile)
    }

    // 标题栏
    RowLayout {
        Layout.fillWidth: true
        Label {
            text: qsTr("文字与水印")
            color: "#ffffff"
            font.pixelSize: 15
            font.bold: true
            Layout.fillWidth: true
        }
        PanelButton {
            text: qsTr("重置")
            implicitHeight: 28
            enabled: appController.hasImage
            onClicked: {
                if (root.activeSubTab === 0) {
                    appController.clearTextLayers()
                } else {
                    appController.resetWatermark()
                }
            }
        }
    }

    // 二级功能切换：文字工具 / 可见水印
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        PanelButton {
            Layout.fillWidth: true
            implicitHeight: 34
            text: appController.textLayerCount > 0
                  ? qsTr("文字工具 (%1)").arg(appController.textLayerCount)
                  : qsTr("文字工具")
            active: root.activeSubTab === 0
            onClicked: root.activeSubTab = 0
        }
        PanelButton {
            Layout.fillWidth: true
            implicitHeight: 34
            text: appController.wmEnabled ? qsTr("● 可见水印") : qsTr("可见水印")
            active: root.activeSubTab === 1
            onClicked: root.activeSubTab = 1
        }
    }

    Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

    // =========================================================================
    // 子页 0：文字工具（支持添加与独立编辑多个文本框）
    // =========================================================================
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 10
        visible: root.activeSubTab === 0

        // 添加与清空操作栏
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            PanelButton {
                Layout.fillWidth: true
                implicitHeight: 34
                text: qsTr("+ 添加文本框")
                active: appController.hasImage
                enabled: appController.hasImage
                onClicked: appController.addTextLayer()
            }
            PanelButton {
                implicitWidth: 68
                implicitHeight: 34
                text: qsTr("清空")
                danger: true
                enabled: appController.hasImage && appController.textLayerCount > 0
                onClicked: appController.clearTextLayers()
            }
        }

        // 文本框图层列表
        Label {
            visible: appController.textLayerCount === 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: "#8e8e8e"
            font.pixelSize: 12
            text: appController.hasImage
                  ? qsTr("当前暂无文本框，点击上方“+ 添加文本框”可添加一个或多个独立文字图层。")
                  : qsTr("请先打开一张图像。")
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            visible: appController.textLayerCount > 0

            Label {
                text: qsTr("文本框列表（点击选中编辑，画布可直接拖拽）")
                color: "#b8b8b8"
                font.pixelSize: 11
            }

            Repeater {
                model: appController.textLayerCount
                delegate: Rectangle {
                    id: layerRow
                    Layout.fillWidth: true
                    implicitHeight: 36
                    radius: 5
                    readonly property int rev: appController.textRevision
                    readonly property var info: (rev >= 0) ? appController.textLayerInfo(index) : ({})
                    readonly property bool isSelected: appController.selectedTextIndex === index
                    readonly property bool isVis: info.visible !== undefined ? info.visible : true
                    readonly property string previewText: {
                        var s = info.content ? String(info.content).replace(/\n/g, " ").trim() : ""
                        return s.length > 0 ? s : qsTr("(空文字)")
                    }

                    color: isSelected ? "#1e2e3e" : "#232323"
                    border.width: isSelected ? 1.5 : 1
                    border.color: isSelected ? "#4da6ff" : "#343434"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 6
                        spacing: 6

                        // 颜色小点 + 文本摘要（点击选中该文本框）
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            RowLayout {
                                anchors.fill: parent
                                spacing: 6
                                Rectangle {
                                    width: 10; height: 10; radius: 5
                                    color: layerRow.info.color ? layerRow.info.color : "#ffffff"
                                    border.color: "#666666"; border.width: 1
                                    opacity: layerRow.isVis ? 1.0 : 0.35
                                }
                                Label {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    font.pixelSize: 12
                                    font.bold: layerRow.isSelected
                                    color: layerRow.isVis ? "#f0f0f0" : "#777777"
                                    text: "#" + (index + 1) + "  " + layerRow.previewText
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appController.selectedTextIndex = index
                            }
                        }

                        PanelButton {
                            implicitWidth: 42
                            implicitHeight: 24
                            labelPixelSize: 11
                            text: layerRow.isVis ? qsTr("显示") : qsTr("隐藏")
                            active: layerRow.isVis
                            onClicked: appController.setTextLayerVisible(index, !layerRow.isVis)
                        }

                        PanelButton {
                            implicitWidth: 28
                            implicitHeight: 24
                            labelPixelSize: 11
                            text: "✕"
                            danger: true
                            onClicked: appController.removeTextLayer(index)
                        }
                    }
                }
            }
        }

        // 当前选中文本框属性编辑区
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 10
            visible: appController.hasSelectedText

            Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

            Label {
                text: qsTr("编辑当前选中：文本框 #%1（支持多行）").arg(appController.selectedTextIndex + 1)
                color: "#4da6ff"
                font.pixelSize: 12
                font.bold: true
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 68
                radius: 4
                color: "#242424"
                border.color: textInputArea.activeFocus ? "#4da6ff" : "#3a3a3a"
                border.width: 1

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 4
                    TextArea {
                        id: textInputArea
                        enabled: appController.hasImage && appController.hasSelectedText
                        color: "#ffffff"
                        selectedTextColor: "#ffffff"
                        selectionColor: "#1e88e5"
                        placeholderText: qsTr("输入自定义文字...")
                        placeholderTextColor: "#777777"
                        wrapMode: TextArea.Wrap
                        background: null
                        onTextChanged: {
                            if (!root.syncingText && appController.hasSelectedText &&
                                appController.textContent !== text) {
                                appController.textContent = text
                            }
                        }
                    }
                }
            }

            // 字体与样式
            Label {
                text: qsTr("字体与样式")
                color: "#b8b8b8"
                font.pixelSize: 12
            }

            ComboBox {
                Layout.fillWidth: true
                enabled: appController.hasImage && appController.hasSelectedText
                model: appController.availableFonts
                currentIndex: Math.max(0, appController.availableFonts.indexOf(appController.textFontFamily))
                onActivated: function(index) {
                    appController.textFontFamily = appController.availableFonts[index]
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                PanelButton {
                    Layout.fillWidth: true
                    text: qsTr("粗体")
                    active: appController.textBold
                    enabled: appController.hasImage && appController.hasSelectedText
                    onClicked: appController.textBold = !appController.textBold
                }
                PanelButton {
                    Layout.fillWidth: true
                    text: qsTr("斜体")
                    active: appController.textItalic
                    enabled: appController.hasImage && appController.hasSelectedText
                    onClicked: appController.textItalic = !appController.textItalic
                }
                PanelButton {
                    Layout.fillWidth: true
                    text: qsTr("阴影")
                    active: appController.textShadow
                    enabled: appController.hasImage && appController.hasSelectedText
                    onClicked: appController.textShadow = !appController.textShadow
                }
            }

            // 颜色选择
            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("文字颜色")
                    color: "#b8b8b8"
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }
                PanelButton {
                    text: qsTr("自定义...")
                    implicitHeight: 26
                    labelPixelSize: 11
                    enabled: appController.hasImage && appController.hasSelectedText
                    onClicked: textColorDialog.open()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.colorPresets
                    delegate: Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 22
                        radius: 4
                        color: modelData
                        border.width: Qt.colorEqual(appController.textColor, modelData) ? 2 : 1
                        border.color: Qt.colorEqual(appController.textColor, modelData) ? "#4da6ff" : "#555555"
                        MouseArea {
                            anchors.fill: parent
                            enabled: appController.hasImage && appController.hasSelectedText
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.textColor = modelData
                        }
                    }
                }
            }

            // 字号
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("字号"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                    Label { text: appController.textFontSize; color: "#4da6ff"; font.pixelSize: 12 }
                }
                Slider {
                    Layout.fillWidth: true
                    from: 16; to: 160; stepSize: 1; live: true
                    enabled: appController.hasImage && appController.hasSelectedText
                    value: appController.textFontSize
                    onMoved: appController.textFontSize = Math.round(value)
                }
            }

            // 不透明度
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("不透明度"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                    Label { text: Math.round(appController.textOpacity) + "%"; color: "#4da6ff"; font.pixelSize: 12 }
                }
                Slider {
                    Layout.fillWidth: true
                    from: 0; to: 100; stepSize: 1; live: true
                    enabled: appController.hasImage && appController.hasSelectedText
                    value: appController.textOpacity
                    onMoved: appController.textOpacity = Math.round(value)
                }
            }

            // 旋转角度
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("旋转角度"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                    Label { text: appController.textAngle.toFixed(1) + "°"; color: "#4da6ff"; font.pixelSize: 12 }
                    PanelButton {
                        text: "0°"
                        implicitWidth: 38
                        implicitHeight: 24
                        labelPixelSize: 11
                        enabled: appController.hasImage && appController.hasSelectedText && Math.abs(appController.textAngle) > 0.01
                        onClicked: appController.textAngle = 0.0
                    }
                }
                Slider {
                    Layout.fillWidth: true
                    from: -180; to: 180; stepSize: 0.5; live: true
                    enabled: appController.hasImage && appController.hasSelectedText
                    value: appController.textAngle
                    onMoved: appController.textAngle = Math.round(value * 2.0) / 2.0
                }
            }

            // 画布位置
            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("位置：X %1%  Y %2%")
                          .arg(Math.round(appController.textPosX * 100))
                          .arg(Math.round(appController.textPosY * 100))
                    color: "#a8a8a8"
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }
                PanelButton {
                    text: qsTr("居中")
                    implicitWidth: 52
                    implicitHeight: 26
                    labelPixelSize: 11
                    enabled: appController.hasImage && appController.hasSelectedText
                    onClicked: appController.setTextPosition(0.5, 0.5)
                }
            }
        }
    }

    // =========================================================================
    // 子页 1：可见水印（文字 / 图标 + 旋转平铺 / 单点定位）
    // =========================================================================
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 10
        visible: root.activeSubTab === 1

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("启用可见水印")
                color: "#e0e0e0"
                font.pixelSize: 13
                Layout.fillWidth: true
            }
            Switch {
                enabled: appController.hasImage
                checked: appController.wmEnabled
                onToggled: appController.wmEnabled = checked
            }
        }

        // 水印来源：文字水印 / 图标水印
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            PanelButton {
                Layout.fillWidth: true
                text: qsTr("文字水印")
                enabled: appController.hasImage
                active: appController.wmSourceType === 0
                onClicked: appController.wmSourceType = 0
            }
            PanelButton {
                Layout.fillWidth: true
                text: qsTr("图标水印")
                enabled: appController.hasImage
                active: appController.wmSourceType === 1
                onClicked: appController.wmSourceType = 1
            }
        }

        // 文字水印设置区
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: appController.wmSourceType === 0

            TextField {
                Layout.fillWidth: true
                enabled: appController.hasImage
                color: "#ffffff"
                placeholderText: qsTr("输入水印文字...")
                placeholderTextColor: "#777777"
                text: appController.wmText
                onTextChanged: {
                    if (appController.wmText !== text) {
                        appController.wmText = text
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                ComboBox {
                    Layout.fillWidth: true
                    enabled: appController.hasImage
                    model: appController.availableFonts
                    currentIndex: Math.max(0, appController.availableFonts.indexOf(appController.wmFontFamily))
                    onActivated: function(index) {
                        appController.wmFontFamily = appController.availableFonts[index]
                    }
                }
                PanelButton {
                    implicitWidth: 56
                    implicitHeight: 36
                    text: qsTr("粗体")
                    enabled: appController.hasImage
                    active: appController.wmBold
                    onClicked: appController.wmBold = !appController.wmBold
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("水印颜色"); color: "#b8b8b8"; font.pixelSize: 12; Layout.fillWidth: true }
                PanelButton {
                    text: qsTr("自定义...")
                    implicitHeight: 26
                    labelPixelSize: 11
                    enabled: appController.hasImage
                    onClicked: wmColorDialog.open()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.colorPresets
                    delegate: Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 22
                        radius: 4
                        color: modelData
                        border.width: Qt.colorEqual(appController.wmColor, modelData) ? 2 : 1
                        border.color: Qt.colorEqual(appController.wmColor, modelData) ? "#4da6ff" : "#555555"
                        MouseArea {
                            anchors.fill: parent
                            enabled: appController.hasImage
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.wmColor = modelData
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("水印字号"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                    Label { text: appController.wmFontSize; color: "#4da6ff"; font.pixelSize: 12 }
                }
                Slider {
                    Layout.fillWidth: true
                    from: 12; to: 120; stepSize: 1; live: true
                    enabled: appController.hasImage
                    value: appController.wmFontSize
                    onMoved: appController.wmFontSize = Math.round(value)
                }
            }
        }

        // 图标水印设置区
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: appController.wmSourceType === 1

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                PanelButton {
                    Layout.fillWidth: true
                    implicitHeight: 34
                    text: qsTr("选择本地图标")
                    enabled: appController.hasImage
                    onClicked: iconFileDialog.open()
                }
                PanelButton {
                    Layout.fillWidth: true
                    implicitHeight: 34
                    text: qsTr("内置示例徽标")
                    enabled: appController.hasImage
                    onClicked: appController.useBuiltinWatermarkIcon()
                }
            }

            Label {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                color: appController.wmHasIcon ? "#8bc34a" : "#9e9e9e"
                font.pixelSize: 11
                text: appController.wmHasIcon
                      ? (qsTr("当前图标：") + appController.wmIconName)
                      : qsTr("尚未选择图标，可导入 PNG 透明图标或点击“内置示例徽标”。")
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("图标大小"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                    Label { text: Math.round(appController.wmIconScale) + "%"; color: "#4da6ff"; font.pixelSize: 12 }
                }
                Slider {
                    Layout.fillWidth: true
                    from: 5; to: 50; stepSize: 1; live: true
                    enabled: appController.hasImage
                    value: appController.wmIconScale
                    onMoved: appController.wmIconScale = Math.round(value)
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#2b2b2b" }

        // 排布模式：旋转平铺 / 单点定位
        Label {
            text: qsTr("排布模式")
            color: "#b8b8b8"
            font.pixelSize: 12
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            PanelButton {
                Layout.fillWidth: true
                text: qsTr("旋转平铺")
                enabled: appController.hasImage
                active: appController.wmMode === 1
                onClicked: appController.wmMode = 1
            }
            PanelButton {
                Layout.fillWidth: true
                text: qsTr("单点定位")
                enabled: appController.hasImage
                active: appController.wmMode === 0
                onClicked: appController.wmMode = 0
            }
        }

        // 不透明度
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("不透明度"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                Label { text: Math.round(appController.wmOpacity) + "%"; color: "#4da6ff"; font.pixelSize: 12 }
            }
            Slider {
                Layout.fillWidth: true
                from: 0; to: 100; stepSize: 1; live: true
                enabled: appController.hasImage
                value: appController.wmOpacity
                onMoved: appController.wmOpacity = Math.round(value)
            }
        }

        // 旋转角度 + 快捷固定角度按钮（清晰文字标识）
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                Label { text: qsTr("旋转角度"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                Label { text: appController.wmAngle.toFixed(1) + "°"; color: "#4da6ff"; font.pixelSize: 12 }
            }
            Slider {
                Layout.fillWidth: true
                from: -180; to: 180; stepSize: 1; live: true
                enabled: appController.hasImage
                value: appController.wmAngle
                onMoved: appController.wmAngle = Math.round(value)
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.anglePresets
                    delegate: PanelButton {
                        Layout.fillWidth: true
                        implicitHeight: 30
                        text: (modelData > 0 ? "+" : "") + modelData + "°"
                        enabled: appController.hasImage
                        active: Math.abs(appController.wmAngle - modelData) < 0.5
                        onClicked: appController.wmAngle = modelData
                    }
                }
            }
        }

        // 平铺专属参数
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            visible: appController.wmMode === 1

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("水平间距"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                    Label { text: Math.round(appController.wmSpacingX); color: "#4da6ff"; font.pixelSize: 12 }
                }
                Slider {
                    Layout.fillWidth: true
                    from: 0; to: 400; stepSize: 5; live: true
                    enabled: appController.hasImage
                    value: appController.wmSpacingX
                    onMoved: appController.wmSpacingX = Math.round(value)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("垂直间距"); color: "#c8c8c8"; font.pixelSize: 12; Layout.fillWidth: true }
                    Label { text: Math.round(appController.wmSpacingY); color: "#4da6ff"; font.pixelSize: 12 }
                }
                Slider {
                    Layout.fillWidth: true
                    from: 0; to: 400; stepSize: 5; live: true
                    enabled: appController.hasImage
                    value: appController.wmSpacingY
                    onMoved: appController.wmSpacingY = Math.round(value)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("错位排布（防伪砖墙）")
                    color: "#c8c8c8"
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }
                Switch {
                    enabled: appController.hasImage
                    checked: appController.wmStagger
                    onToggled: appController.wmStagger = checked
                }
            }
        }

        // 单点定位专属参数（九宫格快捷位置）
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            visible: appController.wmMode === 0

            Label {
                text: qsTr("快捷位置（九宫格）")
                color: "#b8b8b8"
                font.pixelSize: 12
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 3
                rowSpacing: 6
                columnSpacing: 6
                Repeater {
                    model: root.anchorPresets
                    delegate: PanelButton {
                        Layout.fillWidth: true
                        implicitHeight: 30
                        text: modelData.label
                        enabled: appController.hasImage
                        onClicked: appController.setWmPosition(modelData.x, modelData.y)
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: "#8a8a8a"
                font.pixelSize: 11
                text: qsTr("提示：也可直接在左侧画布拖拽橙色水印框微调位置。")
            }
        }
    }
}

import QtQuick

Item {
    id: overlay

    // 0 = 交互文字图层列表, 1 = 交互单点可见水印
    property int activeSubTab: 0

    // 多文本框交互层（使用整数 model 防止拖拽时重建代理导致丢失鼠标捕获）
    Repeater {
        model: appController.textLayerCount
        delegate: Item {
            id: textHandle
            readonly property int rev: appController.textRevision
            readonly property var info: (rev >= 0) ? appController.textLayerInfo(index) : ({})
            readonly property bool isSelected: appController.selectedTextIndex === index
            readonly property bool isVis: info.visible !== undefined ? info.visible : false
            readonly property real normX: info.posX !== undefined ? info.posX : 0.5
            readonly property real normY: info.posY !== undefined ? info.posY : 0.5
            readonly property real normW: info.boxNormW !== undefined ? info.boxNormW : 0.0
            readonly property real normH: info.boxNormH !== undefined ? info.boxNormH : 0.0

            visible: isVis && overlay.activeSubTab === 0 && overlay.width > 0 && overlay.height > 0
            z: isSelected ? 10 : 1
            width: Math.max(56, normW * overlay.width)
            height: Math.max(36, normH * overlay.height)
            x: normX * overlay.width - width * 0.5
            y: normY * overlay.height - height * 0.5

            Rectangle {
                anchors.fill: parent
                color: textDragArea.pressed
                       ? "#264da6ff"
                       : (textHandle.isSelected ? "#144da6ff" : "#084da6ff")
                border.color: textHandle.isSelected ? "#4da6ff" : "#804da6ff"
                border.width: textHandle.isSelected ? 1.8 : 1
                radius: 3
            }

            // 选中框中心准星
            Rectangle {
                visible: textHandle.isSelected
                anchors.centerIn: parent
                width: 10; height: 1.5
                color: "#cc4da6ff"
            }
            Rectangle {
                visible: textHandle.isSelected
                anchors.centerIn: parent
                width: 1.5; height: 10
                color: "#cc4da6ff"
            }

            // 顶部编号提示条
            Rectangle {
                anchors.bottom: parent.top
                anchors.bottomMargin: 4
                anchors.horizontalCenter: parent.horizontalCenter
                radius: 3
                color: textHandle.isSelected ? "#dd1e88e5" : "#aa1e1e1e"
                width: textTag.implicitWidth + 10
                height: textTag.implicitHeight + 4
                Text {
                    id: textTag
                    anchors.centerIn: parent
                    text: textHandle.isSelected
                          ? qsTr("文字 #%1（拖拽定位）").arg(index + 1)
                          : qsTr("#%1").arg(index + 1)
                    color: "#ffffff"
                    font.pixelSize: 10
                }
            }

            MouseArea {
                id: textDragArea
                anchors.fill: parent
                cursorShape: Qt.SizeAllCursor
                property real pressX: 0
                property real pressY: 0
                property real startPosX: 0.5
                property real startPosY: 0.5

                onPressed: function(mouse) {
                    appController.selectedTextIndex = index
                    var pt = mapToItem(overlay, mouse.x, mouse.y)
                    pressX = pt.x
                    pressY = pt.y
                    startPosX = textHandle.normX
                    startPosY = textHandle.normY
                }
                onPositionChanged: function(mouse) {
                    if (!pressed || overlay.width <= 0 || overlay.height <= 0) return
                    var pt = mapToItem(overlay, mouse.x, mouse.y)
                    var nx = Math.max(0.0, Math.min(1.0, startPosX + (pt.x - pressX) / overlay.width))
                    var ny = Math.max(0.0, Math.min(1.0, startPosY + (pt.y - pressY) / overlay.height))
                    appController.setTextLayerPosition(index, nx, ny)
                }
                onWheel: function(wheel) {
                    wheel.accepted = false
                }
            }
        }
    }

    // 单点水印拖拽框（当水印开启、单点模式且处于水印子页时显示）
    Item {
        id: wmHandle
        visible: appController.wmEnabled && appController.wmMode === 0 &&
                 overlay.activeSubTab === 1 && overlay.width > 0 && overlay.height > 0
        width: Math.max(56, appController.wmBoxNormW * overlay.width)
        height: Math.max(36, appController.wmBoxNormH * overlay.height)
        x: appController.wmPosX * overlay.width - width * 0.5
        y: appController.wmPosY * overlay.height - height * 0.5

        Rectangle {
            anchors.fill: parent
            color: wmDragArea.pressed ? "#22ffb74d" : "#12ffb74d"
            border.color: "#ffb74d"
            border.width: 1.5
            radius: 3
        }

        Rectangle {
            anchors.centerIn: parent
            width: 10; height: 1.5
            color: "#ccffb74d"
        }
        Rectangle {
            anchors.centerIn: parent
            width: 1.5; height: 10
            color: "#ccffb74d"
        }

        Rectangle {
            anchors.bottom: parent.top
            anchors.bottomMargin: 4
            anchors.horizontalCenter: parent.horizontalCenter
            radius: 3
            color: "#cc1e1e1e"
            width: wmTag.implicitWidth + 10
            height: wmTag.implicitHeight + 4
            Text {
                id: wmTag
                anchors.centerIn: parent
                text: qsTr("拖拽定位水印")
                color: "#ffcc80"
                font.pixelSize: 10
            }
        }

        MouseArea {
            id: wmDragArea
            anchors.fill: parent
            cursorShape: Qt.SizeAllCursor
            property real pressX: 0
            property real pressY: 0
            property real startPosX: 0.85
            property real startPosY: 0.88

            onPressed: function(mouse) {
                var pt = mapToItem(overlay, mouse.x, mouse.y)
                pressX = pt.x
                pressY = pt.y
                startPosX = appController.wmPosX
                startPosY = appController.wmPosY
            }
            onPositionChanged: function(mouse) {
                if (!pressed || overlay.width <= 0 || overlay.height <= 0) return
                var pt = mapToItem(overlay, mouse.x, mouse.y)
                var nx = Math.max(0.0, Math.min(1.0, startPosX + (pt.x - pressX) / overlay.width))
                var ny = Math.max(0.0, Math.min(1.0, startPosY + (pt.y - pressY) / overlay.height))
                appController.setWmPosition(nx, ny)
            }
            onWheel: function(wheel) {
                wheel.accepted = false
            }
        }
    }
}

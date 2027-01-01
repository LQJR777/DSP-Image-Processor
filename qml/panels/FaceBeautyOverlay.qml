import QtQuick

Item {
    id: overlay

    // 多人脸检测框与椭圆羽化区域可视化叠加层（支持画布微调与删除）
    Repeater {
        model: appController.faceCount
        delegate: Item {
            id: faceBox
            readonly property int rev: appController.faceBoxesRevision
            readonly property var info: (rev >= 0) ? appController.faceRectInfo(index) : ({})
            readonly property real normX: info.x !== undefined ? info.x : 0.0
            readonly property real normY: info.y !== undefined ? info.y : 0.0
            readonly property real normW: info.width !== undefined ? info.width : 0.0
            readonly property real normH: info.height !== undefined ? info.height : 0.0
            readonly property real conf: info.confidence !== undefined ? info.confidence : 0.0

            visible: overlay.width > 0 && overlay.height > 0 && normW > 0 && normH > 0
            x: normX * overlay.width
            y: normY * overlay.height
            width: normW * overlay.width
            height: normH * overlay.height

            // 矩形人脸外框
            Rectangle {
                anchors.fill: parent
                color: moveArea.pressed ? "#184caf50" : "transparent"
                border.color: "#4caf50"
                border.width: 1.5
                radius: 4
            }

            // 内部椭圆美颜羽化范围示意（对应 core 0.46W / 0.48H 椭圆半轴）
            Rectangle {
                anchors.centerIn: parent
                width: parent.width * 0.92
                height: parent.height * 0.96
                radius: Math.min(width, height) * 0.5
                color: "#1266bb6a"
                border.color: "#8866bb6a"
                border.width: 1
            }

            // 拖动整框微调位置
            MouseArea {
                id: moveArea
                anchors.fill: parent
                cursorShape: Qt.SizeAllCursor
                property real pressX: 0
                property real pressY: 0
                property real startX: 0
                property real startY: 0

                onPressed: function(mouse) {
                    var pt = mapToItem(overlay, mouse.x, mouse.y)
                    pressX = pt.x
                    pressY = pt.y
                    startX = faceBox.normX
                    startY = faceBox.normY
                }
                onPositionChanged: function(mouse) {
                    if (!pressed || overlay.width <= 0 || overlay.height <= 0) return
                    var pt = mapToItem(overlay, mouse.x, mouse.y)
                    var nx = startX + (pt.x - pressX) / overlay.width
                    var ny = startY + (pt.y - pressY) / overlay.height
                    appController.updateFaceRect(index, nx, ny, faceBox.normW, faceBox.normH)
                }
                onWheel: function(wheel) {
                    wheel.accepted = false
                }
            }

            // 顶部置信度标签
            Rectangle {
                anchors.bottom: parent.top
                anchors.bottomMargin: 4
                anchors.left: parent.left
                radius: 3
                color: "#dd2e7d32"
                width: labelText.implicitWidth + 10
                height: labelText.implicitHeight + 4
                Text {
                    id: labelText
                    anchors.centerIn: parent
                    color: "#ffffff"
                    font.pixelSize: 10
                    text: faceBox.conf > 0.01
                          ? qsTr("人脸 #%1 (%2%)").arg(index + 1).arg(Math.round(faceBox.conf * 100))
                          : qsTr("手动区 #%1").arg(index + 1)
                }
            }

            // 右上角删除按钮
            Rectangle {
                width: 18; height: 18; radius: 9
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.topMargin: -9
                anchors.rightMargin: -9
                z: 6
                color: delArea.containsMouse ? "#e53935" : "#cc2b2b2b"
                border.color: "#ffffff"
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: "✕"
                    color: "#ffffff"
                    font.pixelSize: 10
                }
                MouseArea {
                    id: delArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: appController.removeFaceRect(index)
                }
            }

            // 右下角缩放手柄
            Rectangle {
                width: 14; height: 14; radius: 3
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: -7
                anchors.bottomMargin: -7
                z: 6
                color: "#4caf50"
                border.color: "#ffffff"
                border.width: 1

                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    cursorShape: Qt.SizeFDiagCursor
                    property real pressX: 0
                    property real pressY: 0
                    property real startW: 0
                    property real startH: 0

                    onPressed: function(mouse) {
                        var pt = mapToItem(overlay, mouse.x, mouse.y)
                        pressX = pt.x
                        pressY = pt.y
                        startW = faceBox.normW
                        startH = faceBox.normH
                    }
                    onPositionChanged: function(mouse) {
                        if (!pressed || overlay.width <= 0 || overlay.height <= 0) return
                        var pt = mapToItem(overlay, mouse.x, mouse.y)
                        var nw = startW + (pt.x - pressX) / overlay.width
                        var nh = startH + (pt.y - pressY) / overlay.height
                        appController.updateFaceRect(index, faceBox.normX, faceBox.normY, nw, nh)
                    }
                    onWheel: function(wheel) {
                        wheel.accepted = false
                    }
                }
            }
        }
    }
}

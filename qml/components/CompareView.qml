import QtQuick
import QtQuick.Controls

// 前后对比视图：底层显示处理后图像，上层按分割线裁剪显示原图
Item {
    id: root
    property url beforeSource
    property url afterSource
    property real split: width / 2

    // 处理后图像（全幅底层）
    Image {
        anchors.fill: parent
        fillMode: Image.Stretch
        source: root.afterSource
        cache: false
    }

    // 原图（左侧裁剪区）
    Item {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: root.split
        clip: true
        Image {
            width: root.width
            height: root.height
            fillMode: Image.Stretch
            source: root.beforeSource
            cache: false
        }
    }

    // 分割线
    Rectangle {
        x: root.split - 1
        width: 2
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        color: "#ffffff"
    }

    // 拖动分割线
    MouseArea {
        anchors.fill: parent
        onPositionChanged: function(mouse) {
            if (pressed)
                root.split = Math.max(0, Math.min(root.width, mouse.x))
        }
    }

    // 左右角标
    Label {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 8
        text: qsTr("原图")
        color: "#ffffff"
        font.pixelSize: 11
        background: Rectangle { color: "#99000000"; radius: 3 }
    }
    Label {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 8
        text: qsTr("处理后")
        color: "#ffffff"
        font.pixelSize: 11
        background: Rectangle { color: "#99000000"; radius: 3 }
    }
}

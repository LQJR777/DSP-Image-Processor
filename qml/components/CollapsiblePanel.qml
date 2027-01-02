import QtQuick
import QtQuick.Controls

// 可折叠分组面板：标题栏 + 展开箭头 + 内容区
Column {
    id: root
    property string title: ""
    property bool expanded: true
    default property alias content: container.data

    Rectangle {
        width: parent.width
        height: 32
        radius: 4
        color: "#252525"
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            text: root.title
            color: "#e0e0e0"
            font.pixelSize: 12
            font.bold: true
        }
        Label {
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: root.expanded ? "▾" : "▸"
            color: "#9e9e9e"
        }
        MouseArea {
            anchors.fill: parent
            onClicked: root.expanded = !root.expanded
        }
    }
    Column {
        id: container
        width: parent.width
        visible: root.expanded
        spacing: 8
        topPadding: root.expanded ? 8 : 0
    }
}

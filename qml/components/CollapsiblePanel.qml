// 自研通用控件：可折叠面板
import QtQuick
import QtQuick.Controls

Column {
    id: root
    property string title: ""
    property bool expanded: true
    default property alias content: container.data

    Rectangle {
        width: parent.width
        height: 32
        color: "#252525"
        Label {
            anchors.verticalCenter: parent.verticalCenter
            x: 8
            text: root.title
            color: "#e0e0e0"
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
    }
}

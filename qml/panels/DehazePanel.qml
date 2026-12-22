// 去雾面板（占位实现）
import QtQuick
import QtQuick.Controls

Column {
    spacing: 8
    Label { text: qsTr("去雾（暗通道先验 + 导向滤波）"); color: "#e0e0e0" }
    // TODO: 去雾强度、大气光 A 手动/自动、透射率最小值的调节
}

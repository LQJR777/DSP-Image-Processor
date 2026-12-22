// 美颜面板（占位实现）
import QtQuick
import QtQuick.Controls

Column {
    spacing: 8
    Label { text: qsTr("人脸美颜（仅作用于检测到的人脸区域）"); color: "#e0e0e0" }
    // TODO: 磨皮强度、美白、红润度等参数，结果经后台线程计算
}

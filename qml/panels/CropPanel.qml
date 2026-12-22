// 裁剪面板：交互式裁剪框（占位实现）
import QtQuick
import QtQuick.Controls

Column {
    spacing: 8
    Label { text: qsTr("裁剪（自由比例 / 比例锁定）"); color: "#e0e0e0" }
    // TODO: 在画布上叠加可拖拽的矩形 ROI，输出裁剪参数给 AppController
}

import QtQuick

Item {
    id: overlay

    // 0 表示自由比例，> 0 表示锁定的像素宽高比（width / height）
    property real lockedAspect: 0.0

    readonly property real boxX: appController.cropX * width
    readonly property real boxY: appController.cropY * height
    readonly property real boxW: appController.cropW * width
    readonly property real boxH: appController.cropH * height
    readonly property real minBoxPx: Math.max(24, Math.min(width, height) * 0.04)

    function commitPixels(px, py, pw, ph) {
        if (width <= 0 || height <= 0) return
        appController.setCropRect(px / width, py / height, pw / width, ph / height)
    }

    // 拖动四角或四边时按边界与比例约束更新裁剪框
    function applyResize(mode, startX, startY, startW, startH, dx, dy) {
        var minW = minBoxPx
        var minH = minBoxPx
        if (lockedAspect > 0) {
            if (lockedAspect >= 1.0) {
                minH = minBoxPx
                minW = minH * lockedAspect
            } else {
                minW = minBoxPx
                minH = minW / lockedAspect
            }
        }

        var left = startX
        var top = startY
        var right = startX + startW
        var bottom = startY + startH

        if (lockedAspect <= 0) {
            // 自由比例：直接独立移动对应边界
            if (mode.indexOf("l") !== -1) left = Math.max(0, Math.min(right - minW, startX + dx))
            if (mode.indexOf("r") !== -1) right = Math.min(width, Math.max(left + minW, startX + startW + dx))
            if (mode.indexOf("t") !== -1) top = Math.max(0, Math.min(bottom - minH, startY + dy))
            if (mode.indexOf("b") !== -1) bottom = Math.min(height, Math.max(top + minH, startY + startH + dy))
            commitPixels(left, top, right - left, bottom - top)
            return
        }

        // 锁定宽高比模式
        var aspect = lockedAspect
        var newX = startX
        var newY = startY
        var newW = startW
        var newH = startH

        if (mode === "tl" || mode === "tr" || mode === "bl" || mode === "br") {
            var anchorX = (mode === "tl" || mode === "bl") ? right : left
            var anchorY = (mode === "tl" || mode === "tr") ? bottom : top
            var dirX = (mode === "tl" || mode === "bl") ? -1 : 1
            var dirY = (mode === "tl" || mode === "tr") ? -1 : 1

            var maxAvailW = dirX < 0 ? anchorX : (width - anchorX)
            var maxAvailH = dirY < 0 ? anchorY : (height - anchorY)

            var rawW = Math.max(minW, dirX < 0 ? (anchorX - (startX + dx)) : ((startX + startW + dx) - anchorX))
            var rawH = Math.max(minH, dirY < 0 ? (anchorY - (startY + dy)) : ((startY + startH + dy) - anchorY))

            // 选择变化幅度更大的轴作为主驱动轴
            if (Math.abs(rawW - startW) >= Math.abs(rawH - startH) * aspect) {
                newW = rawW
                newH = newW / aspect
            } else {
                newH = rawH
                newW = newH * aspect
            }

            if (newW > maxAvailW) {
                newW = maxAvailW
                newH = newW / aspect
            }
            if (newH > maxAvailH) {
                newH = maxAvailH
                newW = newH * aspect
            }

            newX = dirX < 0 ? (anchorX - newW) : anchorX
            newY = dirY < 0 ? (anchorY - newH) : anchorY
        } else if (mode === "l" || mode === "r") {
            var centerY = startY + startH * 0.5
            var maxHalfH = Math.min(centerY, height - centerY)
            var maxWByH = maxHalfH * 2 * aspect
            var maxWByEdge = mode === "l" ? right : (width - left)
            var limitW = Math.min(maxWByH, maxWByEdge)
            newW = Math.max(minW, Math.min(limitW, mode === "l" ? (startW - dx) : (startW + dx)))
            newH = newW / aspect
            newX = mode === "l" ? (right - newW) : left
            newY = centerY - newH * 0.5
        } else if (mode === "t" || mode === "b") {
            var centerX = startX + startW * 0.5
            var maxHalfW = Math.min(centerX, width - centerX)
            var maxHByW = (maxHalfW * 2) / aspect
            var maxHByEdge = mode === "t" ? bottom : (height - top)
            var limitH = Math.min(maxHByW, maxHByEdge)
            newH = Math.max(minH, Math.min(limitH, mode === "t" ? (startH - dy) : (startH + dy)))
            newW = newH * aspect
            newX = centerX - newW * 0.5
            newY = mode === "t" ? (bottom - newH) : top
        }

        commitPixels(newX, newY, newW, newH)
    }

    // 裁剪框外部四块半透明暗化遮罩
    Rectangle {
        x: 0; y: 0
        width: overlay.width
        height: Math.max(0, overlay.boxY)
        color: "#99000000"
    }
    Rectangle {
        x: 0; y: overlay.boxY + overlay.boxH
        width: overlay.width
        height: Math.max(0, overlay.height - (overlay.boxY + overlay.boxH))
        color: "#99000000"
    }
    Rectangle {
        x: 0; y: overlay.boxY
        width: Math.max(0, overlay.boxX)
        height: Math.max(0, overlay.boxH)
        color: "#99000000"
    }
    Rectangle {
        x: overlay.boxX + overlay.boxW; y: overlay.boxY
        width: Math.max(0, overlay.width - (overlay.boxX + overlay.boxW))
        height: Math.max(0, overlay.boxH)
        color: "#99000000"
    }

    // 裁剪框主体（支持拖动平移）
    Item {
        id: cropFrame
        x: overlay.boxX
        y: overlay.boxY
        width: overlay.boxW
        height: overlay.boxH

        // 拖动框内平移整个裁剪区域
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.SizeAllCursor
            property real pressGlobalX: 0
            property real pressGlobalY: 0
            property real startBoxX: 0
            property real startBoxY: 0

            onPressed: function(mouse) {
                var pt = mapToItem(overlay, mouse.x, mouse.y)
                pressGlobalX = pt.x
                pressGlobalY = pt.y
                startBoxX = overlay.boxX
                startBoxY = overlay.boxY
            }
            onPositionChanged: function(mouse) {
                if (!pressed) return
                var pt = mapToItem(overlay, mouse.x, mouse.y)
                var nx = Math.max(0, Math.min(overlay.width - overlay.boxW, startBoxX + (pt.x - pressGlobalX)))
                var ny = Math.max(0, Math.min(overlay.height - overlay.boxH, startBoxY + (pt.y - pressGlobalY)))
                overlay.commitPixels(nx, ny, overlay.boxW, overlay.boxH)
            }
        }

        // 外边框
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: "#ffffff"
            border.width: 1.5
        }

        // 三分法九宫格辅助线
        Rectangle { x: parent.width / 3; y: 0; width: 1; height: parent.height; color: "#77ffffff" }
        Rectangle { x: parent.width * 2 / 3; y: 0; width: 1; height: parent.height; color: "#77ffffff" }
        Rectangle { x: 0; y: parent.height / 3; width: parent.width; height: 1; color: "#77ffffff" }
        Rectangle { x: 0; y: parent.height * 2 / 3; width: parent.width; height: 1; color: "#77ffffff" }

        // 裁剪框尺寸气泡提示
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 8
            visible: parent.width > 96 && parent.height > 44
            radius: 4
            color: "#b0121212"
            width: dimText.implicitWidth + 12
            height: dimText.implicitHeight + 6

            Text {
                id: dimText
                anchors.centerIn: parent
                color: "#f0f0f0"
                font.pixelSize: 11
                text: Math.max(1, Math.round(appController.cropW * appController.preCropWidth))
                      + " × "
                      + Math.max(1, Math.round(appController.cropH * appController.preCropHeight))
            }
        }

        // 8 个可拖拽缩放手柄（四角 + 四边中点）
        component ResizeHandle: MouseArea {
            id: handle
            property string mode: ""
            width: 22
            height: 22
            z: 5
            property real pressX: 0
            property real pressY: 0
            property real startX: 0
            property real startY: 0
            property real startW: 0
            property real startH: 0

            onPressed: function(mouse) {
                var pt = mapToItem(overlay, mouse.x, mouse.y)
                pressX = pt.x
                pressY = pt.y
                startX = overlay.boxX
                startY = overlay.boxY
                startW = overlay.boxW
                startH = overlay.boxH
            }
            onPositionChanged: function(mouse) {
                if (!pressed) return
                var pt = mapToItem(overlay, mouse.x, mouse.y)
                overlay.applyResize(handle.mode, startX, startY, startW, startH,
                                    pt.x - pressX, pt.y - pressY)
            }

            Rectangle {
                anchors.centerIn: parent
                width: (handle.mode.length === 2) ? 10 : ((handle.mode === "t" || handle.mode === "b") ? 18 : 4)
                height: (handle.mode.length === 2) ? 10 : ((handle.mode === "l" || handle.mode === "r") ? 18 : 4)
                radius: 2
                color: "#ffffff"
                border.color: "#222222"
                border.width: 1
            }
        }

        ResizeHandle { mode: "tl"; x: -11; y: -11; cursorShape: Qt.SizeFDiagCursor }
        ResizeHandle { mode: "tr"; x: parent.width - 11; y: -11; cursorShape: Qt.SizeBDiagCursor }
        ResizeHandle { mode: "bl"; x: -11; y: parent.height - 11; cursorShape: Qt.SizeBDiagCursor }
        ResizeHandle { mode: "br"; x: parent.width - 11; y: parent.height - 11; cursorShape: Qt.SizeFDiagCursor }
        ResizeHandle { mode: "t"; x: parent.width * 0.5 - 11; y: -11; cursorShape: Qt.SizeVerCursor }
        ResizeHandle { mode: "b"; x: parent.width * 0.5 - 11; y: parent.height - 11; cursorShape: Qt.SizeVerCursor }
        ResizeHandle { mode: "l"; x: -11; y: parent.height * 0.5 - 11; cursorShape: Qt.SizeHorCursor }
        ResizeHandle { mode: "r"; x: parent.width - 11; y: parent.height * 0.5 - 11; cursorShape: Qt.SizeHorCursor }
    }
}

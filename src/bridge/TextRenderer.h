// ============================================================================
//  TextRenderer.h —— 文字渲染与像素图层合成桥接
//
//  设计思路：Qt 只负责把文字栅格化成位图并交给 core；文字图层的
//  “像素 Alpha 叠加、水印平铺、旋转”等合成算法属于 core（手写实现），
//  此处仅做桥接。
// ============================================================================
#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QString>

#include "bridge/ImageProvider.h"
#include "core/ImageBuffer.h"

namespace dsp {

class TextRenderer {
public:
    /// 用 Qt 将文字渲染为 RGBA 位图（透明背景）
    static QImage rasterize(const QString &text,
                            const QFont &font,
                            const QColor &color);
    /// 将 QImage 转为 ImageBuffer（供 core 合成算法使用）
    static ImageBuffer toBuffer(const QImage &image);
    /// 将已合成好的 ImageBuffer 转回 QImage
    static QImage toImage(const ImageBuffer &buffer) { return ImageProvider::toQImage(buffer); }
};

} // namespace dsp

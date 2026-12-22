#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QString>

#include "bridge/ImageProvider.h"
#include "core/ImageBuffer.h"

namespace dsp {

// 负责将文字栅格化为 RGBA 位图，供 core 层做后续混合叠加
class TextRenderer {
public:
    static QImage rasterize(const QString &text,
                            const QFont &font,
                            const QColor &color);
    static ImageBuffer toBuffer(const QImage &image);
    static QImage toImage(const ImageBuffer &buffer) { return ImageProvider::toQImage(buffer); }
};

} // namespace dsp

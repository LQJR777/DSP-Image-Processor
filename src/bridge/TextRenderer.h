#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QString>

#include "bridge/ImageProvider.h"
#include "core/ImageBuffer.h"

namespace dsp {

struct TextRenderOptions {
    QString text;
    QString fontFamily;
    int pixelSize = 48;
    QColor color = Qt::white;
    bool bold = false;
    bool italic = false;
    bool shadowEnabled = false;
    QColor shadowColor = QColor(0, 0, 0, 160);
};

// 负责将文字与内置徽标栅格化为 RGBA 位图，供 core 层做后续混合叠加
class TextRenderer {
public:
    static QImage rasterize(const QString &text,
                            const QFont &font,
                            const QColor &color);
    static ImageBuffer rasterizeToBuffer(const TextRenderOptions &opts);
    static ImageBuffer createBuiltinLogoStamp(int sizePx = 256);
    static ImageBuffer toBuffer(const QImage &image);
    static QImage toImage(const ImageBuffer &buffer) { return ImageProvider::toQImage(buffer); }
};

} // namespace dsp

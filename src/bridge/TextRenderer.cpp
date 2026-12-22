#include "bridge/TextRenderer.h"

#include <QFontMetrics>
#include <QPainter>

#include <cstring>

namespace dsp {

QImage TextRenderer::rasterize(const QString &text, const QFont &font, const QColor &color)
{
    QFontMetrics fm(font);
    const QRect br = fm.boundingRect(text);
    // 预留 4px 边距避免边缘裁切
    QImage img(br.width() + 8, br.height() + 8, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(4 - br.left(), 4 - br.top(), text);
    painter.end();
    return img;
}

ImageBuffer TextRenderer::toBuffer(const QImage &image)
{
    if (image.isNull()) return {};
    const QImage rgba = image.convertToFormat(QImage::Format_RGBA8888);
    ImageBuffer buf(rgba.width(), rgba.height());
    for (int y = 0; y < rgba.height(); ++y) {
        std::memcpy(buf.row(y), rgba.constScanLine(y),
                    static_cast<std::size_t>(rgba.width()) * 4);
    }
    return buf;
}

} // namespace dsp

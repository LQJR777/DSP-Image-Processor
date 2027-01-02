#include "bridge/TextRenderer.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPen>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dsp {

QImage TextRenderer::rasterize(const QString &text, const QFont &font, const QColor &color)
{
    if (text.isEmpty()) return {};
    QFontMetrics fm(font);
    const QRect br = fm.boundingRect(text);
    const int w = std::max(1, br.width()) + 8;
    const int h = std::max(1, br.height()) + 8;
    QImage img(w, h, QImage::Format_RGBA8888_Premultiplied);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(4 - br.left(), 4 - br.top(), text);
    painter.end();
    return img.convertToFormat(QImage::Format_RGBA8888);
}

ImageBuffer TextRenderer::rasterizeToBuffer(const TextRenderOptions &opts)
{
    QString normalized = opts.text;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (normalized.trimmed().isEmpty() || opts.pixelSize <= 0) {
        return {};
    }

    QFont font;
    if (!opts.fontFamily.isEmpty()) {
        font.setFamily(opts.fontFamily);
    }
    const int px = std::max(6, opts.pixelSize);
    font.setPixelSize(px);
    font.setBold(opts.bold);
    font.setItalic(opts.italic);

    const QFontMetrics fm(font);
    const QStringList lines = normalized.split(QLatin1Char('\n'));
    int maxLineW = 1;
    for (const QString &line : lines) {
        const int adv = fm.horizontalAdvance(line);
        const int bw = fm.boundingRect(line).width();
        maxLineW = std::max(maxLineW, std::max(adv, bw));
    }

    const int lineHeight = std::max(1, fm.height());
    const int lineStep = std::max(lineHeight, fm.lineSpacing());
    const int totalH = static_cast<int>(lines.size() - 1) * lineStep + lineHeight;

    // 预留充足边距以兼容斜体右探、中文上下沿与阴影偏移
    const int pad = std::max(8, px / 4);
    const int shadowOffset = opts.shadowEnabled ? std::max(2, px / 16) : 0;
    const int imgW = maxLineW + pad * 2 + shadowOffset;
    const int imgH = totalH + pad * 2 + shadowOffset;

    QImage img(imgW, imgH, QImage::Format_RGBA8888_Premultiplied);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setFont(font);

    if (opts.shadowEnabled) {
        painter.setPen(opts.shadowColor);
        for (int i = 0; i < lines.size(); ++i) {
            const QRect r(pad + shadowOffset, pad + shadowOffset + i * lineStep, maxLineW, lineHeight);
            painter.drawText(r, Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextDontClip, lines[i]);
        }
    }

    painter.setPen(opts.color);
    for (int i = 0; i < lines.size(); ++i) {
        const QRect r(pad, pad + i * lineStep, maxLineW, lineHeight);
        painter.drawText(r, Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextDontClip, lines[i]);
    }
    painter.end();

    return toBuffer(img);
}

ImageBuffer TextRenderer::createBuiltinLogoStamp(int sizePx)
{
    const int s = std::clamp(sizePx, 64, 1024);
    QImage img(s, s, QImage::Format_RGBA8888_Premultiplied);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const double cx = s * 0.5;
    const double cy = s * 0.5;
    const double outerR = s * 0.44;
    const double innerR = s * 0.36;

    // 外圈双环徽标
    painter.setBrush(QColor(20, 24, 32, 130));
    painter.setPen(QPen(QColor(255, 255, 255, 235), std::max(2.0, s * 0.032)));
    painter.drawEllipse(QPointF(cx, cy), outerR, outerR);

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(110, 190, 255, 220), std::max(1.5, s * 0.014)));
    painter.drawEllipse(QPointF(cx, cy), innerR, innerR);

    // 中心 DSP 标识字样
    QFont titleFont(QStringLiteral("Arial"));
    titleFont.setPixelSize(std::max(14, static_cast<int>(std::lround(s * 0.24))));
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor(255, 255, 255, 245));
    painter.drawText(QRectF(0.0, s * 0.28, s, s * 0.30), Qt::AlignCenter, QStringLiteral("DSP"));

    QFont subFont(QStringLiteral("Arial"));
    subFont.setPixelSize(std::max(9, static_cast<int>(std::lround(s * 0.085))));
    subFont.setLetterSpacing(QFont::PercentageSpacing, 120.0);
    painter.setFont(subFont);
    painter.setPen(QColor(180, 220, 255, 230));
    painter.drawText(QRectF(0.0, s * 0.57, s, s * 0.16), Qt::AlignCenter, QStringLiteral("STUDIO"));

    painter.end();
    return toBuffer(img);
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

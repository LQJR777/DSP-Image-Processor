// ============================================================================
//  ImageProvider.cpp
// ============================================================================
#include "bridge/ImageProvider.h"

#include <cstring>

namespace dsp {

ImageProvider::ImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage ImageProvider::toQImage(const ImageBuffer &buffer)
{
    if (buffer.empty()) return {};
    // 复制一份数据，保证 QImage 生命周期独立于 ImageBuffer
    QImage img(buffer.width(), buffer.height(), QImage::Format_RGBA8888);
    for (int y = 0; y < buffer.height(); ++y) {
        std::memcpy(img.scanLine(y), buffer.row(y),
                    static_cast<std::size_t>(buffer.width()) * 4);
    }
    return img;
}

void ImageProvider::setImage(const ImageBuffer &buffer)
{
    QImage img = toQImage(buffer);
    std::lock_guard<std::mutex> lock(m_mutex);
    m_image = std::move(img);
}

QImage ImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    Q_UNUSED(id);
    std::lock_guard<std::mutex> lock(m_mutex);
    QImage img = m_image;
    if (img.isNull()) return {};
    if (size) *size = img.size();
    if (requestedSize.isValid() && requestedSize != img.size())
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}

} // namespace dsp

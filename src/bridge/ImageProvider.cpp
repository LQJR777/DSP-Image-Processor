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
    QImage img(buffer.width(), buffer.height(), QImage::Format_RGBA8888);
    for (int y = 0; y < buffer.height(); ++y) {
        std::memcpy(img.scanLine(y), buffer.row(y),
                    static_cast<std::size_t>(buffer.width()) * 4);
    }
    return img;
}

void ImageProvider::setImage(const ImageBuffer &buffer)
{
    setQImage(toQImage(buffer));
}

void ImageProvider::setQImage(QImage image)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_image = std::move(image);
}

void ImageProvider::setOriginal(QImage image)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_original = std::move(image);
}

QImage ImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    QImage img = (id == QLatin1String("original")) ? m_original : m_image;
    if (img.isNull()) return {};
    if (size) *size = img.size();
    if (requestedSize.isValid() && requestedSize != img.size())
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}

} // namespace dsp

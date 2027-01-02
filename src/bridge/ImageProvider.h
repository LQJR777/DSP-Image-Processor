#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QString>

#include <mutex>

#include "core/ImageBuffer.h"

namespace dsp {

// 内存图像提供者，QML 通过递增 URL 版本号触发刷新
class ImageProvider : public QQuickImageProvider {
public:
    ImageProvider();

    static QImage toQImage(const ImageBuffer &buffer);

    void setImage(const ImageBuffer &buffer);
    void setQImage(QImage image);
    void setOriginal(QImage image);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    QImage m_image;
    QImage m_original;
    mutable std::mutex m_mutex;
};

} // namespace dsp

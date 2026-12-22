// ============================================================================
//  ImageProvider.h —— QQuickImageProvider 桥接（内存中转，不写硬盘临时文件）
//
//  QML 端通过   image://processor/preview?v=<递增版本号>   触发刷新；
//  版本号变化会让 QML 重新向提供者请求图像，从而实现“拖动滑块实时预览”。
// ============================================================================
#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QString>

#include <mutex>

#include "core/ImageBuffer.h"

namespace dsp {

class ImageProvider : public QQuickImageProvider {
public:
    ImageProvider();

    /// 将 ImageBuffer 转为 QImage（一次 memcpy，格式 RGBA8888）
    static QImage toQImage(const ImageBuffer &buffer);

    /// 桥接层调用：更新要提供给 QML 的图像（线程安全）
    void setImage(const ImageBuffer &buffer);

    /// QQuickImageProvider 接口：id 形如 "preview"?v=12，这里忽略查询串取路径
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    QImage m_image;
    mutable std::mutex m_mutex;
};

} // namespace dsp

// ============================================================================
//  AppController.cpp
// ============================================================================
#include "bridge/AppController.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QImage>
#include <QQuickImageProvider>
#include <QtConcurrent/QtConcurrentRun>

#include <atomic>
#include <cstring>

#include "bridge/ImageProvider.h"

namespace dsp {

namespace {
/// 将 QImage 转为 ImageBuffer（RGBA8888）
ImageBuffer toBuffer(const QImage &image)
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
} // namespace

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_stale(std::make_shared<std::atomic_bool>(false))
{
}

void AppController::setBrightness(double v)
{
    if (qFuzzyCompare(m_params.brightness + 1.0, v + 1.0)) return;
    m_params.brightness = v;
    emit brightnessChanged();
    requestPreview();
}

void AppController::setContrast(double v)
{
    if (qFuzzyCompare(m_params.contrast + 1.0, v + 1.0)) return;
    m_params.contrast = v;
    emit contrastChanged();
    requestPreview();
}

bool AppController::loadImage(const QString &fileUrl)
{
    const QUrl url(fileUrl);
    const QString path = url.isLocalFile() ? url.toLocalFile() : fileUrl;
    QImage img(path);
    if (img.isNull()) {
        emit errorOccurred(QStringLiteral("无法打开图像：") + path);
        return false;
    }
    m_pipeline.setSource(toBuffer(img));
    requestPreview();
    return true;
}

bool AppController::saveImage(const QString &fileUrl)
{
    const QUrl url(fileUrl);
    const QString path = url.isLocalFile() ? url.toLocalFile() : fileUrl;
    const ImageBuffer out = m_pipeline.apply();
    const QImage img = ImageProvider::toQImage(out);
    if (img.isNull() || !img.save(path)) {
        emit errorOccurred(QStringLiteral("保存失败：") + path);
        return false;
    }
    return true;
}

void AppController::requestPreview()
{
    if (m_pipeline.source().empty()) return;
    // 标记旧的异步任务过期
    m_stale->store(true);
    m_stale = std::make_shared<std::atomic_bool>(false);

    if (!m_busy) {
        m_busy = true;
        emit busyChanged();
    }

    auto stale = m_stale;
    auto *watcher = new QFutureWatcher<ImageBuffer>(this);
    connect(watcher, &QFutureWatcher<ImageBuffer>::finished, this, [this, watcher, stale]() {
        const ImageBuffer result = watcher->result();
        watcher->deleteLater();
        if (stale->load()) return; // 已有更新的请求，丢弃本次结果
        if (m_provider) m_provider->setImage(result);
        m_busy = false;
        emit busyChanged();
        bumpPreviewUrl();
    });

    m_pipeline.setParams(m_params);
    // 复制一份管线到后台线程执行，避免与主线程的参数写入竞争
    const Pipeline pipelineCopy = m_pipeline;
    watcher->setFuture(QtConcurrent::run([pipelineCopy]() { return pipelineCopy.apply(); }));
}

void AppController::bumpPreviewUrl()
{
    ++m_previewVersion;
    m_previewUrl = QUrl(QStringLiteral("image://processor/preview?v=%1").arg(m_previewVersion));
    emit previewVersionChanged();
    emit previewUrlChanged();
}

} // namespace dsp

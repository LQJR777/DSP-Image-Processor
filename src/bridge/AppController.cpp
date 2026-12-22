#include "bridge/AppController.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QImage>
#include <QQuickImageProvider>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <atomic>
#include <cstring>

#include "bridge/ImageProvider.h"

namespace dsp {

namespace {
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

double clamp01(double v) noexcept
{
    return std::clamp(v, 0.0, 1.0);
}
} // namespace

AppController::AppController(QObject *parent)
    : QObject(parent)
    , m_stale(std::make_shared<std::atomic_bool>(false))
{
}

int AppController::preCropWidth() const noexcept
{
    int w = 0, h = 0;
    geometry::computePreCropSize(m_pipeline.source().width(), m_pipeline.source().height(),
                                 m_params.geometry, w, h);
    return w;
}

int AppController::preCropHeight() const noexcept
{
    int w = 0, h = 0;
    geometry::computePreCropSize(m_pipeline.source().width(), m_pipeline.source().height(),
                                 m_params.geometry, w, h);
    return h;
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

void AppController::setFreeAngle(double angleDegrees)
{
    const double clamped = std::clamp(angleDegrees, -180.0, 180.0);
    if (qFuzzyCompare(m_params.geometry.freeAngle + 360.0, clamped + 360.0)) return;
    m_params.geometry.freeAngle = clamped;
    emit geometryChanged();
    requestPreview();
}

void AppController::setExpandCanvas(bool expand)
{
    if (m_params.geometry.expandCanvas == expand) return;
    m_params.geometry.expandCanvas = expand;
    emit geometryChanged();
    requestPreview();
}

void AppController::setAutoCropAfterRotate(bool autoCrop)
{
    if (m_params.geometry.autoCropAfterRotate == autoCrop) return;
    m_params.geometry.autoCropAfterRotate = autoCrop;
    emit geometryChanged();
    requestPreview();
}

void AppController::setCropEditMode(bool enabled)
{
    if (m_cropEditMode == enabled) return;
    m_cropEditMode = enabled;
    emit cropEditModeChanged();
    requestPreview();
}

void AppController::rotateLeft90()
{
    if (!hasImage()) return;
    m_params.geometry.quarterTurns = (m_params.geometry.quarterTurns + 3) % 4;

    // 将归一化裁剪框同步逆时针旋转 90°，保持选中构图区域一致
    const auto old = m_params.geometry.crop;
    m_params.geometry.crop = geometry::NormalizedRect{
        clamp01(old.y),
        clamp01(1.0 - old.x - old.width),
        clamp01(old.height),
        clamp01(old.width)
    };

    emit geometryChanged();
    emit cropChanged();
    requestPreview();
}

void AppController::rotateRight90()
{
    if (!hasImage()) return;
    m_params.geometry.quarterTurns = (m_params.geometry.quarterTurns + 1) % 4;

    // 将归一化裁剪框同步顺时针旋转 90°，保持选中构图区域一致
    const auto old = m_params.geometry.crop;
    m_params.geometry.crop = geometry::NormalizedRect{
        clamp01(1.0 - old.y - old.height),
        clamp01(old.x),
        clamp01(old.height),
        clamp01(old.width)
    };

    emit geometryChanged();
    emit cropChanged();
    requestPreview();
}

void AppController::toggleFlipHorizontal()
{
    if (!hasImage()) return;
    m_params.geometry.flipHorizontal = !m_params.geometry.flipHorizontal;
    m_params.geometry.crop.x = clamp01(1.0 - m_params.geometry.crop.x - m_params.geometry.crop.width);
    emit geometryChanged();
    emit cropChanged();
    requestPreview();
}

void AppController::toggleFlipVertical()
{
    if (!hasImage()) return;
    m_params.geometry.flipVertical = !m_params.geometry.flipVertical;
    m_params.geometry.crop.y = clamp01(1.0 - m_params.geometry.crop.y - m_params.geometry.crop.height);
    emit geometryChanged();
    emit cropChanged();
    requestPreview();
}

void AppController::setCropRect(double x, double y, double w, double h)
{
    constexpr double kMinSize = 0.02;
    const double nw = std::clamp(w, kMinSize, 1.0);
    const double nh = std::clamp(h, kMinSize, 1.0);
    const double nx = std::clamp(x, 0.0, 1.0 - nw);
    const double ny = std::clamp(y, 0.0, 1.0 - nh);

    const auto &cur = m_params.geometry.crop;
    if (qFuzzyCompare(cur.x + 1.0, nx + 1.0) &&
        qFuzzyCompare(cur.y + 1.0, ny + 1.0) &&
        qFuzzyCompare(cur.width + 1.0, nw + 1.0) &&
        qFuzzyCompare(cur.height + 1.0, nh + 1.0)) {
        return;
    }

    m_params.geometry.crop = geometry::NormalizedRect{nx, ny, nw, nh};
    emit cropChanged();
    if (!m_cropEditMode && m_params.geometry.cropEnabled) {
        requestPreview();
    }
}

void AppController::setCropAspectRatio(double aspectRatio)
{
    if (!hasImage()) return;
    const int pw = preCropWidth();
    const int ph = preCropHeight();
    if (pw <= 0 || ph <= 0) return;

    const geometry::CropRect fit = geometry::fitAspectRatio(pw, ph, aspectRatio);
    m_params.geometry.crop = geometry::NormalizedRect{
        static_cast<double>(fit.x) / static_cast<double>(pw),
        static_cast<double>(fit.y) / static_cast<double>(ph),
        static_cast<double>(fit.width) / static_cast<double>(pw),
        static_cast<double>(fit.height) / static_cast<double>(ph)
    };
    emit cropChanged();

    if (!m_cropEditMode) {
        m_cropEditMode = true;
        emit cropEditModeChanged();
        requestPreview();
    }
}

void AppController::applyCrop()
{
    if (!hasImage()) return;
    m_params.geometry.cropEnabled = !m_params.geometry.crop.isFull();
    m_cropEditMode = false;
    emit cropChanged();
    emit cropEditModeChanged();
    requestPreview();
}

void AppController::clearCrop()
{
    m_params.geometry.crop = geometry::NormalizedRect{0.0, 0.0, 1.0, 1.0};
    m_params.geometry.cropEnabled = false;
    emit cropChanged();
    requestPreview();
}

void AppController::resetGeometry()
{
    m_params.geometry = geometry::GeometryParams{};
    m_cropEditMode = false;
    emit geometryChanged();
    emit cropChanged();
    emit cropEditModeChanged();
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
    m_params.geometry = geometry::GeometryParams{};
    m_cropEditMode = false;
    emit geometryChanged();
    emit cropChanged();
    emit cropEditModeChanged();
    emit imageSizeChanged();
    requestPreview();
    return true;
}

bool AppController::saveImage(const QString &fileUrl)
{
    if (!hasImage()) {
        emit errorOccurred(QStringLiteral("当前没有可导出的图像"));
        return false;
    }
    const QUrl url(fileUrl);
    const QString path = url.isLocalFile() ? url.toLocalFile() : fileUrl;
    m_pipeline.setParams(m_params);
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
        if (stale->load()) return;
        if (m_provider) m_provider->setImage(result);
        const bool sizeChanged = (m_imageWidth != result.width() || m_imageHeight != result.height());
        m_imageWidth = result.width();
        m_imageHeight = result.height();
        if (sizeChanged) emit imageSizeChanged();
        m_busy = false;
        emit busyChanged();
        bumpPreviewUrl();
    });

    // 处于裁剪框编辑模式时，预览保留完整旋转后画布以便交互式拖动裁剪框
    AdjustParams previewParams = m_params;
    if (m_cropEditMode) {
        previewParams.geometry.cropEnabled = false;
    }
    m_pipeline.setParams(previewParams);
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

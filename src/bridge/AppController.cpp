#include "bridge/AppController.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QImage>
#include <QQuickImageProvider>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "bridge/ImageProvider.h"

namespace dsp {

namespace {
constexpr int kPreviewMaxLongEdge = 1280;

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

void AppController::updateReportedImageSize()
{
    int outW = 0, outH = 0;
    if (hasImage()) {
        geometry::GeometryParams effective = m_params.geometry;
        if (m_cropEditMode) {
            effective.cropEnabled = false;
        }
        geometry::computeOutputSize(m_pipeline.source().width(), m_pipeline.source().height(),
                                    effective, outW, outH);
    }
    if (m_imageWidth != outW || m_imageHeight != outH) {
        m_imageWidth = outW;
        m_imageHeight = outH;
        emit imageSizeChanged();
    }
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
    // 消除 -0.0 显示与微小浮点噪声，同时保留 0.1° 及更高精度
    const double normalized = (std::fabs(clamped) < 1e-6) ? 0.0 : clamped;
    if (std::fabs(m_params.geometry.freeAngle - normalized) < 1e-6) return;
    m_params.geometry.freeAngle = normalized;
    emit geometryChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::setExpandCanvas(bool expand)
{
    if (m_params.geometry.expandCanvas == expand) return;
    m_params.geometry.expandCanvas = expand;
    emit geometryChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::setAutoCropAfterRotate(bool autoCrop)
{
    if (m_params.geometry.autoCropAfterRotate == autoCrop) return;
    m_params.geometry.autoCropAfterRotate = autoCrop;
    emit geometryChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::setCropEditMode(bool enabled)
{
    if (m_cropEditMode == enabled) return;
    m_cropEditMode = enabled;
    emit cropEditModeChanged();
    updateReportedImageSize();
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
    updateReportedImageSize();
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
    updateReportedImageSize();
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
    if (std::fabs(cur.x - nx) < 1e-6 &&
        std::fabs(cur.y - ny) < 1e-6 &&
        std::fabs(cur.width - nw) < 1e-6 &&
        std::fabs(cur.height - nh) < 1e-6) {
        return;
    }

    m_params.geometry.crop = geometry::NormalizedRect{nx, ny, nw, nh};
    emit cropChanged();
    if (!m_cropEditMode && m_params.geometry.cropEnabled) {
        updateReportedImageSize();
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
        updateReportedImageSize();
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
    updateReportedImageSize();
    requestPreview();
}

void AppController::clearCrop()
{
    m_params.geometry.crop = geometry::NormalizedRect{0.0, 0.0, 1.0, 1.0};
    m_params.geometry.cropEnabled = false;
    emit cropChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::resetGeometry()
{
    m_params.geometry = geometry::GeometryParams{};
    m_cropEditMode = false;
    emit geometryChanged();
    emit cropChanged();
    emit cropEditModeChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::setSmoothMethod(int method)
{
    const int clamped = std::clamp(method, 0, 2);
    const auto m = static_cast<filter::SmoothMethod>(clamped);
    if (m_params.detail.smoothMethod == m) return;
    m_params.detail.smoothMethod = m;
    emit detailChanged();
    requestPreview();
}

void AppController::setGaussianSigma(double sigma)
{
    const double clamped = std::clamp(sigma, 0.1, 10.0);
    if (std::fabs(m_params.detail.gaussianSigma - clamped) < 1e-6) return;
    m_params.detail.gaussianSigma = clamped;
    emit detailChanged();
    requestPreview();
}

void AppController::setBoxRadius(int radius)
{
    const int clamped = std::clamp(radius, 1, 20);
    if (m_params.detail.boxRadius == clamped) return;
    m_params.detail.boxRadius = clamped;
    emit detailChanged();
    requestPreview();
}

void AppController::setSmoothStrength(double strength)
{
    const double clamped = std::clamp(strength, 0.0, 100.0);
    if (std::fabs(m_params.detail.smoothStrength - clamped) < 1e-6) return;
    m_params.detail.smoothStrength = clamped;
    emit detailChanged();
    requestPreview();
}

void AppController::setSharpenMethod(int method)
{
    const int clamped = std::clamp(method, 0, 3);
    const auto m = static_cast<filter::SharpenMethod>(clamped);
    if (m_params.detail.sharpenMethod == m) return;
    m_params.detail.sharpenMethod = m;
    emit detailChanged();
    requestPreview();
}

void AppController::setSharpenAmount(double amount)
{
    const double clamped = std::clamp(amount, 0.0, 100.0);
    if (std::fabs(m_params.detail.sharpenAmount - clamped) < 1e-6) return;
    m_params.detail.sharpenAmount = clamped;
    emit detailChanged();
    requestPreview();
}

void AppController::setUsmRadius(double radius)
{
    const double clamped = std::clamp(radius, 0.3, 8.0);
    if (std::fabs(m_params.detail.usmRadius - clamped) < 1e-6) return;
    m_params.detail.usmRadius = clamped;
    emit detailChanged();
    requestPreview();
}

void AppController::setUsmThreshold(int threshold)
{
    const int clamped = std::clamp(threshold, 0, 64);
    if (m_params.detail.usmThreshold == clamped) return;
    m_params.detail.usmThreshold = clamped;
    emit detailChanged();
    requestPreview();
}

void AppController::setDetailBorderMode(int mode)
{
    const int clamped = std::clamp(mode, 0, 2);
    const auto m = static_cast<BorderMode>(clamped);
    if (m_params.detail.borderMode == m) return;
    m_params.detail.borderMode = m;
    emit detailChanged();
    requestPreview();
}

void AppController::resetDetail()
{
    m_params.detail = filter::DetailParams{};
    emit detailChanged();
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

    const ImageBuffer fullBuf = toBuffer(img);
    m_pipeline.setSource(fullBuf);
    // 生成预览分辨率缓冲，确保大图拖动滑块也能实时 60fps 响应；导出时仍使用 fullBuf
    m_previewSource = std::make_shared<ImageBuffer>(
        geometry::makePreviewBuffer(fullBuf, kPreviewMaxLongEdge));
    ++m_sourceGeneration;
    m_renderPending = false;

    m_params.geometry = geometry::GeometryParams{};
    m_params.detail = filter::DetailParams{};
    m_cropEditMode = false;
    emit geometryChanged();
    emit cropChanged();
    emit cropEditModeChanged();
    emit detailChanged();
    m_imageWidth = fullBuf.width();
    m_imageHeight = fullBuf.height();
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
    if (!m_previewSource || m_previewSource->empty()) return;

    // 单飞合并策略：若后台正在渲染一帧，仅标记有待更新帧，不重复拷贝缓冲或堆积线程任务
    if (m_renderInFlight) {
        m_renderPending = true;
        return;
    }

    dispatchPreviewRender();
}

void AppController::dispatchPreviewRender()
{
    if (!m_previewSource || m_previewSource->empty()) return;

    m_renderInFlight = true;
    m_renderPending = false;

    if (!m_busy) {
        m_busy = true;
        emit busyChanged();
    }

    // 处于裁剪框编辑模式时，预览保留完整旋转后画布以便交互式拖动裁剪框
    AdjustParams previewParams = m_params;
    if (m_cropEditMode) {
        previewParams.geometry.cropEnabled = false;
    }

    // 零拷贝共享预览源图，仅在工作线程内执行管线计算与 QImage 转换
    const auto previewSrc = m_previewSource;
    const std::uint64_t generation = m_sourceGeneration;

    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, generation]() {
        const QImage resultImg = watcher->result();
        watcher->deleteLater();

        m_renderInFlight = false;

        if (generation == m_sourceGeneration && m_provider && !resultImg.isNull()) {
            m_provider->setQImage(resultImg);
            bumpPreviewUrl();
        }

        // 若渲染期间又有新的滑块参数到达，立刻渲染最新一帧，实现丝滑跟手
        if (m_renderPending && generation == m_sourceGeneration) {
            dispatchPreviewRender();
            return;
        }

        if (m_busy) {
            m_busy = false;
            emit busyChanged();
        }
    });

    watcher->setFuture(QtConcurrent::run([previewSrc, previewParams]() {
        const ImageBuffer out = Pipeline::applyTo(*previewSrc, previewParams);
        return ImageProvider::toQImage(out);
    }));
}

void AppController::bumpPreviewUrl()
{
    ++m_previewVersion;
    m_previewUrl = QUrl(QStringLiteral("image://processor/preview?v=%1").arg(m_previewVersion));
    emit previewVersionChanged();
    emit previewUrlChanged();
}

} // namespace dsp

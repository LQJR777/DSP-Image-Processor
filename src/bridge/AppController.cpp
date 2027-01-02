#include "bridge/AppController.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QImage>
#include <QQuickImageProvider>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "bridge/ImageProvider.h"
#include "bridge/TextRenderer.h"

namespace dsp {

namespace {
constexpr int kPreviewMaxLongEdge = 1280;
constexpr double kPi = 3.14159265358979323846;

int relativeSizeToPixels(int relativeSize, int refEdge) noexcept
{
    const double px = static_cast<double>(relativeSize) * static_cast<double>(std::max(1, refEdge)) / 1000.0;
    return std::max(8, static_cast<int>(std::lround(px)));
}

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
    initAvailableFonts();

    // 自动加载内嵌的轻量级 Viola-Jones Haar 级联权重（纯 C++ 核心自行解析与推理）
    if (!beauty::isHaarCascadeLoaded()) {
        QFile resFile(QStringLiteral(":/assets/haarcascade_frontalface_alt2.xml"));
        if (resFile.open(QIODevice::ReadOnly)) {
            const QByteArray data = resFile.readAll();
            beauty::loadHaarCascadeFromMemory(data.constData(), static_cast<std::size_t>(data.size()));
        } else {
            beauty::loadHaarCascade("assets/haarcascade_frontalface_alt2.xml");
        }
    }

    // 局部美颜默认参数（首次开启时自动执行异步检测，拖动滑块时复用缓存人脸框）
    m_params.beauty.skinSmooth = 45.0;
    m_params.beauty.whitening = 20.0;
    m_params.beauty.rosy = 15.0;
    m_params.beauty.useSkinMask = true;
    m_params.beauty.autoDetectIfEmpty = false;

    // 撤销 / 重做：连续参数变化（拖动滑块）延迟合并为一次历史记录
    m_historyTimer = new QTimer(this);
    m_historyTimer->setSingleShot(true);
    m_historyTimer->setInterval(300);
    connect(m_historyTimer, &QTimer::timeout, this, &AppController::commitHistoryNow);
}

void AppController::initAvailableFonts()
{
    const QStringList allFamilies = QFontDatabase::families();
    const QStringList preferred = {
        QStringLiteral("Microsoft YaHei"),
        QStringLiteral("Microsoft YaHei UI"),
        QStringLiteral("SimHei"),
        QStringLiteral("SimSun"),
        QStringLiteral("KaiTi"),
        QStringLiteral("FangSong"),
        QStringLiteral("Segoe UI"),
        QStringLiteral("Arial"),
        QStringLiteral("Georgia"),
        QStringLiteral("Times New Roman"),
        QStringLiteral("Consolas")
    };

    for (const QString &name : preferred) {
        if (allFamilies.contains(name) && !m_availableFonts.contains(name)) {
            m_availableFonts.append(name);
        }
    }
    if (m_availableFonts.isEmpty()) {
        for (int i = 0; i < std::min<int>(12, static_cast<int>(allFamilies.size())); ++i) {
            m_availableFonts.append(allFamilies[i]);
        }
    }
    if (m_availableFonts.isEmpty()) {
        m_availableFonts.append(QStringLiteral("Sans Serif"));
    }

    m_wmFontFamily = m_availableFonts.first();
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
    emit toneChanged();
    requestPreview();
}

void AppController::setExposure(double v)
{
    const double clamped = std::clamp(v, -100.0, 100.0);
    if (std::fabs(m_params.exposure - clamped) < 1e-6) return;
    m_params.exposure = clamped;
    emit toneChanged();
    requestPreview();
}

void AppController::setHistogramEqualize(bool enabled)
{
    if (m_params.histogramEqualize == enabled) return;
    m_params.histogramEqualize = enabled;
    emit toneChanged();
    requestPreview();
}

// ============================================================================
// 色彩调节参数与交互接口
// ============================================================================

void AppController::setSaturation(double v)
{
    const double clamped = std::clamp(v, -100.0, 100.0);
    if (std::fabs(m_params.color.saturation - clamped) < 1e-6) return;
    m_params.color.saturation = clamped;
    emit colorChanged();
    requestPreview();
}

void AppController::setTemperature(double v)
{
    const double clamped = std::clamp(v, -100.0, 100.0);
    if (std::fabs(m_params.color.temperature - clamped) < 1e-6) return;
    m_params.color.temperature = clamped;
    emit colorChanged();
    requestPreview();
}

void AppController::setTint(double v)
{
    const double clamped = std::clamp(v, -100.0, 100.0);
    if (std::fabs(m_params.color.tint - clamped) < 1e-6) return;
    m_params.color.tint = clamped;
    emit colorChanged();
    requestPreview();
}

void AppController::setColorRangeIndex(int index)
{
    const int clamped = std::clamp(index, 0, 7);
    if (m_colorRangeIndex == clamped) return;
    m_colorRangeIndex = clamped;
    emit colorChanged();
}

void AppController::setRangeHueShift(double v)
{
    const double clamped = std::clamp(v, -30.0, 30.0);
    auto &range = m_params.color.hsl[static_cast<std::size_t>(m_colorRangeIndex)];
    if (std::fabs(range.hueShift - clamped) < 1e-6) return;
    range.hueShift = clamped;
    emit colorChanged();
    requestPreview();
}

void AppController::setRangeSaturation(double v)
{
    const double clamped = std::clamp(v, -100.0, 100.0);
    auto &range = m_params.color.hsl[static_cast<std::size_t>(m_colorRangeIndex)];
    if (std::fabs(range.saturation - clamped) < 1e-6) return;
    range.saturation = clamped;
    emit colorChanged();
    requestPreview();
}

void AppController::setRangeLuminance(double v)
{
    const double clamped = std::clamp(v, -100.0, 100.0);
    auto &range = m_params.color.hsl[static_cast<std::size_t>(m_colorRangeIndex)];
    if (std::fabs(range.luminance - clamped) < 1e-6) return;
    range.luminance = clamped;
    emit colorChanged();
    requestPreview();
}

// ============================================================================
// 曲线调整参数与交互接口
// ============================================================================

void AppController::setCurveChannel(int channel)
{
    const int clamped = std::clamp(channel, 0, 3);
    if (m_curveChannel == clamped) return;
    m_curveChannel = clamped;
    emit curvesChanged();
}

void AppController::setCurveMethod(int method)
{
    const int clamped = std::clamp(method, 0, 1);
    const auto m = static_cast<tone::CurveMethod>(clamped);
    if (m_params.curves.method == m) return;
    m_params.curves.method = m;
    emit curvesChanged();
    requestPreview();
}

void AppController::setCurvesEnabled(bool enabled)
{
    if (m_params.curves.enabled == enabled) return;
    m_params.curves.enabled = enabled;
    emit curvesChanged();
    requestPreview();
}

std::vector<tone::CurvePoint> &AppController::curveVector(int channel)
{
    switch (channel) {
    case 1: return m_params.curves.red;
    case 2: return m_params.curves.green;
    case 3: return m_params.curves.blue;
    default: return m_params.curves.rgb;
    }
}

const std::vector<tone::CurvePoint> &AppController::curveVector(int channel) const
{
    switch (channel) {
    case 1: return m_params.curves.red;
    case 2: return m_params.curves.green;
    case 3: return m_params.curves.blue;
    default: return m_params.curves.rgb;
    }
}

QVariantList AppController::curvePoints(int channel) const
{
    QVariantList list;
    const auto &vec = curveVector(channel);
    list.reserve(static_cast<int>(vec.size()));
    for (const auto &p : vec) {
        QVariantMap m;
        m.insert(QStringLiteral("x"), p.x);
        m.insert(QStringLiteral("y"), p.y);
        list.append(m);
    }
    return list;
}

void AppController::setCurvePoints(int channel, const QVariantList &points)
{
    auto &vec = curveVector(channel);
    vec.clear();
    vec.reserve(static_cast<std::size_t>(points.size()));
    for (const QVariant &item : points) {
        const QVariantMap m = item.toMap();
        bool okX = false;
        bool okY = false;
        const double x = m.value(QStringLiteral("x")).toDouble(&okX);
        const double y = m.value(QStringLiteral("y")).toDouble(&okY);
        if (okX && okY) {
            vec.push_back(tone::CurvePoint{std::clamp(x, 0.0, 1.0), std::clamp(y, 0.0, 1.0)});
        }
    }
    // 用户编辑曲线后自动启用，避免"改了曲线却看不到效果"
    m_params.curves.enabled = true;
    emit curvesChanged();
    requestPreview();
}

// 当前通道 256 级曲线查找表：供曲线面板平滑绘制实际生效的曲线
QVariantList AppController::curveLUT(int channel) const
{
    const auto &vec = curveVector(channel);
    const std::vector<std::uint8_t> lut = tone::buildCurveLUT(vec, m_params.curves.method);
    QVariantList list;
    list.reserve(256);
    for (const std::uint8_t v : lut) {
        list.append(static_cast<int>(v));
    }
    return list;
}

// ============================================================================
// 撤销 / 重做
// ============================================================================

bool AppController::canUndo() const noexcept
{
    return m_history.canUndo() || m_historyPending;
}

bool AppController::canRedo() const noexcept
{
    return m_history.canRedo() && !m_historyPending;
}

void AppController::scheduleHistoryCommit()
{
    if (!m_historyTimer) return;
    m_historyTimer->start();
    if (!m_historyPending) {
        m_historyPending = true;
        emit historyChanged();
    }
}

void AppController::commitHistoryNow()
{
    if (m_historyTimer) m_historyTimer->stop();
    if (!m_historyPending) return;
    m_history.push(m_params);
    m_historyPending = false;
    emit historyChanged();
}

void AppController::restoreParamsFromHistory(const AdjustParams &params)
{
    m_params = params;

    // 用恢复后的参数刷新所有界面绑定
    m_cropEditMode = false;
    updateReportedImageSize();
    emit geometryChanged();
    emit cropChanged();
    emit cropEditModeChanged();
    emit brightnessChanged();
    emit contrastChanged();
    emit toneChanged();
    emit colorChanged();
    emit curvesChanged();
    emit dehazeChanged();
    emit detailChanged();
    emit beautyChanged();
    emit faceListChanged();
    emit facesChanged();
    emit watermarkChanged();
    emit textLayerListChanged();
    emit selectedTextChanged();
    notifyTextOverlayUpdated();

    // 恢复参数不应再次记入历史
    requestPreview();
    if (m_historyTimer) m_historyTimer->stop();
    m_historyPending = false;
}

void AppController::undo()
{
    commitHistoryNow();
    if (!m_history.canUndo()) return;
    AdjustParams out;
    if (!m_history.undo(out)) return;
    restoreParamsFromHistory(out);
    emit historyChanged();
}

void AppController::redo()
{
    commitHistoryNow();
    if (!m_history.canRedo()) return;
    AdjustParams out;
    if (!m_history.redo(out)) return;
    restoreParamsFromHistory(out);
    emit historyChanged();
}

// ============================================================================
// 图像去雾参数与交互接口
// ============================================================================

void AppController::setDehazeStrength(double v)
{
    const double clamped = std::clamp(v, 0.0, 100.0);
    if (std::fabs(m_params.dehaze - clamped) < 1e-6) return;
    m_params.dehaze = clamped;
    emit dehazeChanged();
    requestPreview();
}

void AppController::setFreeAngle(double angleDegrees)
{
    const double clamped = std::clamp(angleDegrees, -180.0, 180.0);
    // 消除 -0.0 显示与微小浮点噪声，同时保留 0.1° 及更高精度
    const double normalized = (std::fabs(clamped) < 1e-6) ? 0.0 : clamped;
    if (std::fabs(m_params.geometry.freeAngle - normalized) < 1e-6) return;
    m_params.geometry.freeAngle = normalized;
    markFacesDirty();
    emit geometryChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::setExpandCanvas(bool expand)
{
    if (m_params.geometry.expandCanvas == expand) return;
    m_params.geometry.expandCanvas = expand;
    markFacesDirty();
    emit geometryChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::setAutoCropAfterRotate(bool autoCrop)
{
    if (m_params.geometry.autoCropAfterRotate == autoCrop) return;
    m_params.geometry.autoCropAfterRotate = autoCrop;
    markFacesDirty();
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
    markFacesDirty();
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
    markFacesDirty();
    updateReportedImageSize();
    requestPreview();
}

void AppController::toggleFlipHorizontal()
{
    if (!hasImage()) return;
    m_params.geometry.flipHorizontal = !m_params.geometry.flipHorizontal;
    m_params.geometry.crop.x = clamp01(1.0 - m_params.geometry.crop.x - m_params.geometry.crop.width);
    markFacesDirty();
    emit geometryChanged();
    emit cropChanged();
    requestPreview();
}

void AppController::toggleFlipVertical()
{
    if (!hasImage()) return;
    m_params.geometry.flipVertical = !m_params.geometry.flipVertical;
    m_params.geometry.crop.y = clamp01(1.0 - m_params.geometry.crop.y - m_params.geometry.crop.height);
    markFacesDirty();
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
    markFacesDirty();
    emit cropChanged();
    emit cropEditModeChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::clearCrop()
{
    m_params.geometry.crop = geometry::NormalizedRect{0.0, 0.0, 1.0, 1.0};
    m_params.geometry.cropEnabled = false;
    markFacesDirty();
    emit cropChanged();
    updateReportedImageSize();
    requestPreview();
}

void AppController::resetGeometry()
{
    m_params.geometry = geometry::GeometryParams{};
    m_cropEditMode = false;
    markFacesDirty();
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

void AppController::resetTone()
{
    m_params.brightness = 0.0;
    m_params.exposure = 0.0;
    m_params.contrast = 0.0;
    m_params.histogramEqualize = false;
    emit brightnessChanged();
    emit contrastChanged();
    emit toneChanged();
    requestPreview();
}

void AppController::resetColor()
{
    m_params.color = coloradjust::ColorParams{};
    m_colorRangeIndex = 0;
    emit colorChanged();
    requestPreview();
}

void AppController::resetCurves()
{
    m_params.curves = tone::CurvesParams{};
    emit curvesChanged();
    requestPreview();
}

void AppController::resetDehaze()
{
    m_params.dehaze = 0.0;
    emit dehazeChanged();
    requestPreview();
}

// ============================================================================
// 直方图统计接口
// ============================================================================

QVariantList AppController::histogramToList(const std::uint32_t bins[256]) const
{
    QVariantList list;
    list.reserve(256);
    for (int i = 0; i < 256; ++i) {
        list.append(static_cast<qulonglong>(bins[i]));
    }
    return list;
}

QVariantList AppController::histogramR() const
{
    return histogramToList(m_histogram.r);
}

QVariantList AppController::histogramG() const
{
    return histogramToList(m_histogram.g);
}

QVariantList AppController::histogramB() const
{
    return histogramToList(m_histogram.b);
}

QVariantList AppController::histogramLuma() const
{
    return histogramToList(m_histogram.luma);
}

void AppController::refreshHistogram()
{
    if (!m_previewSource || m_previewSource->empty()) return;
    m_histogram = tone::computeHistogram(*m_previewSource);
    ++m_histogramRevision;
    emit histogramChanged();
}

// ============================================================================
// 文字工具多文本框参数与交互接口
// ============================================================================

void AppController::notifyTextOverlayUpdated()
{
    ++m_textRevision;
    emit textOverlayChanged();
}

bool AppController::textVisible() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].visible : false;
}

QString AppController::textContent() const
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].content : QString();
}

QString AppController::textFontFamily() const
{
    if (hasSelectedText()) {
        return m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].fontFamily;
    }
    return m_availableFonts.isEmpty() ? QString() : m_availableFonts.first();
}

int AppController::textFontSize() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].fontSize : 56;
}

QColor AppController::textColor() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].color : QColor(255, 255, 255);
}

bool AppController::textBold() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].bold : false;
}

bool AppController::textItalic() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].italic : false;
}

bool AppController::textShadow() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].shadow : true;
}

double AppController::textPosX() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].posX : 0.5;
}

double AppController::textPosY() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].posY : 0.5;
}

double AppController::textAngle() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].angle : 0.0;
}

double AppController::textOpacity() const noexcept
{
    return hasSelectedText() ? m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)].opacity : 100.0;
}

void AppController::setSelectedTextIndex(int index)
{
    const int clamped = m_textLayers.empty()
                            ? -1
                            : std::clamp(index, 0, static_cast<int>(m_textLayers.size()) - 1);
    if (m_selectedTextIndex == clamped) return;
    m_selectedTextIndex = clamped;
    emit selectedTextChanged();
    notifyTextOverlayUpdated();
}

void AppController::addTextLayer()
{
    if (!hasImage()) return;

    // 错开默认位置，避免连续新建的文本框完全重叠
    static constexpr double kDefaultPos[5][2] = {
        {0.50, 0.50},
        {0.50, 0.30},
        {0.50, 0.70},
        {0.35, 0.42},
        {0.65, 0.58}
    };
    const int slot = static_cast<int>(m_textLayers.size()) % 5;

    TextLayerItem item;
    item.id = m_nextTextLayerId++;
    item.visible = true;
    item.content = QStringLiteral("文字 %1").arg(item.id);
    item.fontFamily = m_availableFonts.isEmpty() ? QString() : m_availableFonts.first();
    item.fontSize = 56;
    item.color = QColor(255, 255, 255);
    item.bold = false;
    item.italic = false;
    item.shadow = true;
    item.posX = kDefaultPos[slot][0];
    item.posY = kDefaultPos[slot][1];
    item.angle = 0.0;
    item.opacity = 100.0;

    m_textLayers.push_back(std::move(item));
    m_selectedTextIndex = static_cast<int>(m_textLayers.size()) - 1;
    emit textLayerListChanged();
    emit selectedTextChanged();
    notifyTextOverlayUpdated();
    requestPreview();
}

void AppController::removeTextLayer(int index)
{
    if (index < 0 || index >= static_cast<int>(m_textLayers.size())) return;
    m_textLayers.erase(m_textLayers.begin() + index);

    if (m_textLayers.empty()) {
        m_selectedTextIndex = -1;
    } else if (m_selectedTextIndex >= static_cast<int>(m_textLayers.size())) {
        m_selectedTextIndex = static_cast<int>(m_textLayers.size()) - 1;
    } else if (m_selectedTextIndex > index) {
        --m_selectedTextIndex;
    }

    emit textLayerListChanged();
    emit selectedTextChanged();
    notifyTextOverlayUpdated();
    requestPreview();
}

void AppController::setTextLayerVisible(int index, bool visible)
{
    if (index < 0 || index >= static_cast<int>(m_textLayers.size())) return;
    auto &item = m_textLayers[static_cast<std::size_t>(index)];
    if (item.visible == visible) return;
    item.visible = visible;
    notifyTextOverlayUpdated();
    requestPreview();
}

void AppController::setTextLayerPosition(int index, double x, double y)
{
    if (index < 0 || index >= static_cast<int>(m_textLayers.size())) return;
    auto &item = m_textLayers[static_cast<std::size_t>(index)];
    const double nx = clamp01(x);
    const double ny = clamp01(y);
    if (std::fabs(item.posX - nx) < 1e-6 && std::fabs(item.posY - ny) < 1e-6) return;
    item.posX = nx;
    item.posY = ny;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

QVariantMap AppController::textLayerInfo(int index) const
{
    QVariantMap map;
    if (index < 0 || index >= static_cast<int>(m_textLayers.size())) return map;
    const auto &item = m_textLayers[static_cast<std::size_t>(index)];
    map.insert(QStringLiteral("id"), item.id);
    map.insert(QStringLiteral("visible"), item.visible);
    map.insert(QStringLiteral("content"), item.content);
    map.insert(QStringLiteral("posX"), item.posX);
    map.insert(QStringLiteral("posY"), item.posY);
    map.insert(QStringLiteral("boxNormW"), item.boxNormW);
    map.insert(QStringLiteral("boxNormH"), item.boxNormH);
    map.insert(QStringLiteral("color"), item.color);
    return map;
}

void AppController::setTextVisible(bool visible)
{
    if (!hasSelectedText()) return;
    setTextLayerVisible(m_selectedTextIndex, visible);
}

void AppController::setTextContent(const QString &content)
{
    if (!hasSelectedText()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    if (item.content == content) return;
    item.content = content;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextFontFamily(const QString &family)
{
    if (!hasSelectedText() || family.isEmpty()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    if (item.fontFamily == family) return;
    item.fontFamily = family;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextFontSize(int size)
{
    if (!hasSelectedText()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    const int clamped = std::clamp(size, 16, 160);
    if (item.fontSize == clamped) return;
    item.fontSize = clamped;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextColor(const QColor &color)
{
    if (!hasSelectedText() || !color.isValid()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    if (item.color == color) return;
    item.color = color;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextBold(bool bold)
{
    if (!hasSelectedText()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    if (item.bold == bold) return;
    item.bold = bold;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextItalic(bool italic)
{
    if (!hasSelectedText()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    if (item.italic == italic) return;
    item.italic = italic;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextShadow(bool shadow)
{
    if (!hasSelectedText()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    if (item.shadow == shadow) return;
    item.shadow = shadow;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextAngle(double angle)
{
    if (!hasSelectedText()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    const double clamped = std::clamp(angle, -180.0, 180.0);
    const double normalized = (std::fabs(clamped) < 1e-6) ? 0.0 : clamped;
    if (std::fabs(item.angle - normalized) < 1e-6) return;
    item.angle = normalized;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextOpacity(double opacity)
{
    if (!hasSelectedText()) return;
    auto &item = m_textLayers[static_cast<std::size_t>(m_selectedTextIndex)];
    const double clamped = std::clamp(opacity, 0.0, 100.0);
    if (std::fabs(item.opacity - clamped) < 1e-6) return;
    item.opacity = clamped;
    notifyTextOverlayUpdated();
    if (item.visible) requestPreview();
}

void AppController::setTextPosition(double x, double y)
{
    if (!hasSelectedText()) return;
    setTextLayerPosition(m_selectedTextIndex, x, y);
}

void AppController::clearTextLayers()
{
    if (m_textLayers.empty() && m_selectedTextIndex == -1) return;
    m_textLayers.clear();
    m_params.textLayers.clear();
    m_selectedTextIndex = -1;
    m_nextTextLayerId = 1;
    emit textLayerListChanged();
    emit selectedTextChanged();
    notifyTextOverlayUpdated();
    requestPreview();
}

void AppController::resetTextOverlay()
{
    clearTextLayers();
}

// ============================================================================
// 可见水印参数与交互接口
// ============================================================================

void AppController::setWmEnabled(bool enabled)
{
    if (m_params.watermark.enabled == enabled) return;
    m_params.watermark.enabled = enabled;
    emit watermarkChanged();
    requestPreview();
}

void AppController::setWmSourceType(int sourceType)
{
    const int clamped = std::clamp(sourceType, 0, 1);
    if (m_wmSourceType == clamped) return;
    m_wmSourceType = clamped;
    emit watermarkChanged();
    if (m_params.watermark.enabled) requestPreview();
}

void AppController::setWmMode(int mode)
{
    const int clamped = std::clamp(mode, 0, 1);
    const auto m = static_cast<watermark::WatermarkMode>(clamped);
    if (m_params.watermark.mode == m) return;
    m_params.watermark.mode = m;
    emit watermarkChanged();
    if (m_params.watermark.enabled) requestPreview();
}

void AppController::setWmText(const QString &text)
{
    if (m_wmText == text) return;
    m_wmText = text;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_wmSourceType == 0) requestPreview();
}

void AppController::setWmFontFamily(const QString &family)
{
    if (family.isEmpty() || m_wmFontFamily == family) return;
    m_wmFontFamily = family;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_wmSourceType == 0) requestPreview();
}

void AppController::setWmFontSize(int size)
{
    const int clamped = std::clamp(size, 12, 120);
    if (m_wmFontSize == clamped) return;
    m_wmFontSize = clamped;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_wmSourceType == 0) requestPreview();
}

void AppController::setWmColor(const QColor &color)
{
    if (!color.isValid() || m_wmColor == color) return;
    m_wmColor = color;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_wmSourceType == 0) requestPreview();
}

void AppController::setWmBold(bool bold)
{
    if (m_wmBold == bold) return;
    m_wmBold = bold;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_wmSourceType == 0) requestPreview();
}

void AppController::setWmIconScale(double scale)
{
    const double clamped = std::clamp(scale, 5.0, 50.0);
    if (std::fabs(m_params.watermark.targetScale - clamped) < 1e-6) return;
    m_params.watermark.targetScale = clamped;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_wmSourceType == 1) requestPreview();
}

void AppController::setWmAngle(double angle)
{
    const double clamped = std::clamp(angle, -180.0, 180.0);
    const double normalized = (std::fabs(clamped) < 1e-6) ? 0.0 : clamped;
    if (std::fabs(m_params.watermark.angle - normalized) < 1e-6) return;
    m_params.watermark.angle = normalized;
    emit watermarkChanged();
    if (m_params.watermark.enabled) requestPreview();
}

void AppController::setWmOpacity(double opacity)
{
    const double clamped = std::clamp(opacity, 0.0, 100.0);
    if (std::fabs(m_params.watermark.opacity - clamped) < 1e-6) return;
    m_params.watermark.opacity = clamped;
    emit watermarkChanged();
    if (m_params.watermark.enabled) requestPreview();
}

void AppController::setWmSpacingX(double spacing)
{
    const double clamped = std::clamp(spacing, 0.0, 400.0);
    if (std::fabs(m_params.watermark.spacingX - clamped) < 1e-6) return;
    m_params.watermark.spacingX = clamped;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_params.watermark.mode == watermark::WatermarkMode::Tiled) {
        requestPreview();
    }
}

void AppController::setWmSpacingY(double spacing)
{
    const double clamped = std::clamp(spacing, 0.0, 400.0);
    if (std::fabs(m_params.watermark.spacingY - clamped) < 1e-6) return;
    m_params.watermark.spacingY = clamped;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_params.watermark.mode == watermark::WatermarkMode::Tiled) {
        requestPreview();
    }
}

void AppController::setWmStagger(bool stagger)
{
    if (m_params.watermark.stagger == stagger) return;
    m_params.watermark.stagger = stagger;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_params.watermark.mode == watermark::WatermarkMode::Tiled) {
        requestPreview();
    }
}

void AppController::setWmPosition(double x, double y)
{
    const double nx = clamp01(x);
    const double ny = clamp01(y);
    if (std::fabs(m_params.watermark.posX - nx) < 1e-6 &&
        std::fabs(m_params.watermark.posY - ny) < 1e-6) {
        return;
    }
    m_params.watermark.posX = nx;
    m_params.watermark.posY = ny;
    emit watermarkChanged();
    if (m_params.watermark.enabled && m_params.watermark.mode == watermark::WatermarkMode::Single) {
        requestPreview();
    }
}

bool AppController::loadWatermarkIcon(const QString &fileUrl)
{
    const QUrl url(fileUrl);
    const QString path = url.isLocalFile() ? url.toLocalFile() : fileUrl;
    QImage img(path);
    if (img.isNull()) {
        emit errorOccurred(QStringLiteral("无法加载水印图标：") + path);
        return false;
    }

    const ImageBuffer buf = toBuffer(img);
    m_wmIconStamp = std::make_shared<ImageBuffer>(buf);
    m_wmIconName = QStringLiteral("%1 (%2×%3)")
                       .arg(QFileInfo(path).fileName())
                       .arg(buf.width())
                       .arg(buf.height());
    m_wmSourceType = 1;
    m_params.watermark.enabled = true;
    emit watermarkChanged();
    requestPreview();
    return true;
}

void AppController::useBuiltinWatermarkIcon()
{
    const ImageBuffer logo = TextRenderer::createBuiltinLogoStamp(256);
    m_wmIconStamp = std::make_shared<ImageBuffer>(logo);
    m_wmIconName = QStringLiteral("内置示例徽标 (256×256)");
    m_wmSourceType = 1;
    m_params.watermark.enabled = true;
    emit watermarkChanged();
    requestPreview();
}

void AppController::resetWatermark()
{
    m_params.watermark = watermark::WatermarkParams{};
    m_wmSourceType = 0;
    m_wmText = QStringLiteral("© DSP Image Processor");
    if (!m_availableFonts.isEmpty()) m_wmFontFamily = m_availableFonts.first();
    m_wmFontSize = 34;
    m_wmColor = QColor(255, 255, 255);
    m_wmBold = false;
    m_wmTextCacheKey = TextStampCacheKey{};
    m_wmTextPreviewStamp.reset();
    m_wmIconName.clear();
    m_wmIconStamp.reset();
    emit watermarkChanged();
    requestPreview();
}

// ============================================================================
// 人脸检测与局部美颜参数与异步控制接口
// ============================================================================

void AppController::markFacesDirty()
{
    m_facesCacheDirty = true;
    if (!m_params.beauty.faces.empty()) {
        m_faceDetectStatus = QStringLiteral("构图已变更，建议重新检测人脸（当前 %1 个区域）")
                                 .arg(m_params.beauty.faces.size());
        ++m_faceBoxesRevision;
        emit facesChanged();
    }
}

void AppController::updateFaceStatusText()
{
    if (m_faceDetecting) {
        m_faceDetectStatus = QStringLiteral("正在后台检测人脸区域...");
    } else if (m_params.beauty.faces.empty()) {
        m_faceDetectStatus = m_facesCacheDirty
                                 ? QStringLiteral("尚未检测人脸")
                                 : QStringLiteral("未检测到人脸（可手动添加人脸区）");
    } else {
        m_faceDetectStatus = QStringLiteral("已锁定 %1 个人脸区域（背景零改动）")
                                 .arg(m_params.beauty.faces.size());
    }
}

void AppController::setBeautyEnabled(bool enabled)
{
    if (m_params.beauty.enabled == enabled) return;
    m_params.beauty.enabled = enabled;
    emit beautyChanged();

    if (enabled && hasImage() && m_facesCacheDirty && m_params.beauty.faces.empty()) {
        detectFacesNow();
    } else {
        requestPreview();
    }
}

void AppController::setBeautySmooth(double smooth)
{
    const double clamped = std::clamp(smooth, 0.0, 100.0);
    if (std::fabs(m_params.beauty.skinSmooth - clamped) < 1e-6) return;
    m_params.beauty.skinSmooth = clamped;
    emit beautyChanged();
    if (m_params.beauty.enabled) requestPreview();
}

void AppController::setBeautyWhitening(double whitening)
{
    const double clamped = std::clamp(whitening, 0.0, 100.0);
    if (std::fabs(m_params.beauty.whitening - clamped) < 1e-6) return;
    m_params.beauty.whitening = clamped;
    emit beautyChanged();
    if (m_params.beauty.enabled) requestPreview();
}

void AppController::setBeautyRosy(double rosy)
{
    const double clamped = std::clamp(rosy, 0.0, 100.0);
    if (std::fabs(m_params.beauty.rosy - clamped) < 1e-6) return;
    m_params.beauty.rosy = clamped;
    emit beautyChanged();
    if (m_params.beauty.enabled) requestPreview();
}

void AppController::setBeautyUseSkinMask(bool useSkinMask)
{
    if (m_params.beauty.useSkinMask == useSkinMask) return;
    m_params.beauty.useSkinMask = useSkinMask;
    emit beautyChanged();
    if (m_params.beauty.enabled) requestPreview();
}

void AppController::setShowFaceBoxes(bool show)
{
    if (m_showFaceBoxes == show) return;
    m_showFaceBoxes = show;
    emit beautyChanged();
}

void AppController::detectFacesNow()
{
    if (!m_previewSource || m_previewSource->empty()) return;

    const auto previewSrc = m_previewSource;
    const geometry::GeometryParams geo = m_params.geometry;
    const std::uint64_t generation = m_sourceGeneration;
    const std::uint64_t serial = ++m_faceDetectSerial;

    m_faceDetecting = true;
    updateFaceStatusText();
    emit facesChanged();

    auto *watcher = new QFutureWatcher<std::vector<beauty::FaceRect>>(this);
    connect(watcher, &QFutureWatcher<std::vector<beauty::FaceRect>>::finished, this,
            [this, watcher, generation, serial]() {
                const auto detected = watcher->result();
                watcher->deleteLater();

                if (generation != m_sourceGeneration || serial != m_faceDetectSerial) {
                    return;
                }

                m_faceDetecting = false;
                m_facesCacheDirty = false;
                m_params.beauty.faces = detected;
                updateFaceStatusText();
                ++m_faceBoxesRevision;
                emit faceListChanged();
                emit facesChanged();
                if (m_params.beauty.enabled) {
                    requestPreview();
                }
            });

    watcher->setFuture(QtConcurrent::run([previewSrc, geo]() {
        const ImageBuffer aligned = geometry::applyGeometry(*previewSrc, geo);
        return beauty::detectFaces(aligned);
    }));
}

void AppController::addManualFaceRegion()
{
    if (!hasImage()) return;

    const double offset = static_cast<double>(m_params.beauty.faces.size() % 4) * 0.04;
    beauty::FaceRect fr;
    fr.width = 0.30;
    fr.height = 0.38;
    fr.x = std::clamp(0.35 + offset, 0.0, 1.0 - fr.width);
    fr.y = std::clamp(0.26 + offset, 0.0, 1.0 - fr.height);
    fr.confidence = 0.0; // 0 表示手动添加区域

    m_params.beauty.faces.push_back(fr);
    m_facesCacheDirty = false;
    updateFaceStatusText();
    ++m_faceBoxesRevision;
    emit faceListChanged();
    emit facesChanged();
    if (m_params.beauty.enabled) requestPreview();
}

void AppController::updateFaceRect(int index, double x, double y, double w, double h)
{
    if (index < 0 || index >= static_cast<int>(m_params.beauty.faces.size())) return;
    constexpr double kMinBox = 0.06;
    const double nw = std::clamp(w, kMinBox, 1.0);
    const double nh = std::clamp(h, kMinBox, 1.0);
    const double nx = std::clamp(x, 0.0, 1.0 - nw);
    const double ny = std::clamp(y, 0.0, 1.0 - nh);

    auto &fr = m_params.beauty.faces[static_cast<std::size_t>(index)];
    if (std::fabs(fr.x - nx) < 1e-5 && std::fabs(fr.y - ny) < 1e-5 &&
        std::fabs(fr.width - nw) < 1e-5 && std::fabs(fr.height - nh) < 1e-5) {
        return;
    }
    fr.x = nx;
    fr.y = ny;
    fr.width = nw;
    fr.height = nh;
    ++m_faceBoxesRevision;
    emit facesChanged();
    if (m_params.beauty.enabled) requestPreview();
}

void AppController::removeFaceRect(int index)
{
    if (index < 0 || index >= static_cast<int>(m_params.beauty.faces.size())) return;
    m_params.beauty.faces.erase(m_params.beauty.faces.begin() + index);
    updateFaceStatusText();
    ++m_faceBoxesRevision;
    emit faceListChanged();
    emit facesChanged();
    if (m_params.beauty.enabled) requestPreview();
}

QVariantMap AppController::faceRectInfo(int index) const
{
    QVariantMap map;
    if (index < 0 || index >= static_cast<int>(m_params.beauty.faces.size())) return map;
    const auto &fr = m_params.beauty.faces[static_cast<std::size_t>(index)];
    map.insert(QStringLiteral("x"), fr.x);
    map.insert(QStringLiteral("y"), fr.y);
    map.insert(QStringLiteral("width"), fr.width);
    map.insert(QStringLiteral("height"), fr.height);
    map.insert(QStringLiteral("confidence"), fr.confidence);
    return map;
}

void AppController::resetBeauty()
{
    ++m_faceDetectSerial;
    m_faceDetecting = false;
    m_facesCacheDirty = true;
    m_params.beauty = beauty::BeautyParams{};
    m_params.beauty.skinSmooth = 45.0;
    m_params.beauty.whitening = 20.0;
    m_params.beauty.rosy = 15.0;
    m_params.beauty.useSkinMask = true;
    m_params.beauty.autoDetectIfEmpty = false;
    m_showFaceBoxes = true;
    updateFaceStatusText();
    ++m_faceBoxesRevision;
    emit beautyChanged();
    emit faceListChanged();
    emit facesChanged();
    requestPreview();
}

void AppController::refreshPreviewStamps()
{
    if (!m_previewSource || m_previewSource->empty()) return;

    geometry::GeometryParams effectiveGeo = m_params.geometry;
    if (m_cropEditMode) {
        effectiveGeo.cropEnabled = false;
    }
    int prevW = 0, prevH = 0;
    geometry::computeOutputSize(m_previewSource->width(), m_previewSource->height(),
                                effectiveGeo, prevW, prevH);
    const int refEdge = std::max(1, std::min(prevW, prevH));

    // 1. 多文本框印章缓存逐层更新（GUI 线程安全栅格化）
    m_params.textLayers.clear();
    m_params.textLayers.reserve(m_textLayers.size());
    for (auto &item : m_textLayers) {
        watermark::TextOverlayParams tp;
        tp.enabled = item.visible;
        tp.posX = item.posX;
        tp.posY = item.posY;
        tp.angle = item.angle;
        tp.opacity = item.opacity;

        if (item.visible && !item.content.trimmed().isEmpty()) {
            const int actualPx = relativeSizeToPixels(item.fontSize, refEdge);
            const TextStampCacheKey key{
                item.content, item.fontFamily, actualPx,
                item.color.rgba(), item.bold, item.italic, item.shadow
            };
            if (!(key == item.cacheKey) || !item.previewStamp) {
                TextRenderOptions opts;
                opts.text = item.content;
                opts.fontFamily = item.fontFamily;
                opts.pixelSize = actualPx;
                opts.color = item.color;
                opts.bold = item.bold;
                opts.italic = item.italic;
                opts.shadowEnabled = item.shadow;
                item.previewStamp = std::make_shared<ImageBuffer>(TextRenderer::rasterizeToBuffer(opts));
                item.cacheKey = key;
            }
            tp.stamp = item.previewStamp;
        }
        m_params.textLayers.push_back(std::move(tp));
    }

    // 2. 可见水印印章缓存更新
    if (m_params.watermark.enabled) {
        if (m_wmSourceType == 0) {
            m_params.watermark.scaleStampToTarget = false;
            if (!m_wmText.trimmed().isEmpty()) {
                const int actualPx = relativeSizeToPixels(m_wmFontSize, refEdge);
                const TextStampCacheKey key{
                    m_wmText, m_wmFontFamily, actualPx,
                    m_wmColor.rgba(), m_wmBold, false, false
                };
                if (!(key == m_wmTextCacheKey) || !m_wmTextPreviewStamp) {
                    TextRenderOptions opts;
                    opts.text = m_wmText;
                    opts.fontFamily = m_wmFontFamily;
                    opts.pixelSize = actualPx;
                    opts.color = m_wmColor;
                    opts.bold = m_wmBold;
                    opts.italic = false;
                    opts.shadowEnabled = false;
                    m_wmTextPreviewStamp = std::make_shared<ImageBuffer>(TextRenderer::rasterizeToBuffer(opts));
                    m_wmTextCacheKey = key;
                }
                m_params.watermark.stamp = m_wmTextPreviewStamp;
            } else {
                m_params.watermark.stamp.reset();
            }
        } else {
            m_params.watermark.scaleStampToTarget = true;
            m_params.watermark.stamp = m_wmIconStamp;
        }
    } else {
        m_params.watermark.stamp.reset();
    }

    updateOverlayBounds(prevW, prevH);
}

void AppController::updateOverlayBounds(int canvasW, int canvasH)
{
    bool textBoundsChanged = false;
    double newWmW = 0.0, newWmH = 0.0;

    auto calcRotatedNormBox = [canvasW, canvasH](double sw, double sh, double angleDeg,
                                                 double &outNormW, double &outNormH) {
        const double rad = angleDeg * (kPi / 180.0);
        const double c = std::fabs(std::cos(rad));
        const double s = std::fabs(std::sin(rad));
        const double rotW = sw * c + sh * s;
        const double rotH = sw * s + sh * c;
        outNormW = std::clamp(rotW / static_cast<double>(canvasW), 0.0, 1.0);
        outNormH = std::clamp(rotH / static_cast<double>(canvasH), 0.0, 1.0);
    };

    if (canvasW > 0 && canvasH > 0) {
        for (std::size_t i = 0; i < m_textLayers.size(); ++i) {
            double nw = 0.0, nh = 0.0;
            if (i < m_params.textLayers.size() && m_params.textLayers[i].isActive()) {
                calcRotatedNormBox(static_cast<double>(m_params.textLayers[i].stamp->width()),
                                   static_cast<double>(m_params.textLayers[i].stamp->height()),
                                   m_params.textLayers[i].angle, nw, nh);
            }
            if (std::fabs(m_textLayers[i].boxNormW - nw) > 1e-4 ||
                std::fabs(m_textLayers[i].boxNormH - nh) > 1e-4) {
                m_textLayers[i].boxNormW = nw;
                m_textLayers[i].boxNormH = nh;
                textBoundsChanged = true;
            }
        }

        if (m_params.watermark.isActive()) {
            double sw = static_cast<double>(m_params.watermark.stamp->width());
            double sh = static_cast<double>(m_params.watermark.stamp->height());
            if (m_params.watermark.scaleStampToTarget && sw > 0.0 && sh > 0.0) {
                const double refEdge = static_cast<double>(std::min(canvasW, canvasH));
                const double targetLong = std::max(8.0, refEdge * std::clamp(m_params.watermark.targetScale, 5.0, 60.0) / 100.0);
                const double ratio = targetLong / std::max(sw, sh);
                sw *= ratio;
                sh *= ratio;
            }
            calcRotatedNormBox(sw, sh, m_params.watermark.angle, newWmW, newWmH);
        }
    }

    if (textBoundsChanged) {
        notifyTextOverlayUpdated();
    }

    if (std::fabs(m_wmBoxNormW - newWmW) > 1e-4 ||
        std::fabs(m_wmBoxNormH - newWmH) > 1e-4) {
        m_wmBoxNormW = newWmW;
        m_wmBoxNormH = newWmH;
        emit overlayBoundsChanged();
    }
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

    // 缓存原图预览（供前后对比视图使用）
    if (m_provider) {
        m_provider->setOriginal(ImageProvider::toQImage(*m_previewSource));
    }
    ++m_originalVersion;

    m_params.geometry = geometry::GeometryParams{};
    m_params.brightness = 0.0;
    m_params.exposure = 0.0;
    m_params.contrast = 0.0;
    m_params.histogramEqualize = false;
    m_params.curves = tone::CurvesParams{};
    m_params.color = coloradjust::ColorParams{};
    m_params.dehaze = 0.0;
    m_params.detail = filter::DetailParams{};
    m_params.beauty = beauty::BeautyParams{};
    m_params.beauty.skinSmooth = 45.0;
    m_params.beauty.whitening = 20.0;
    m_params.beauty.rosy = 15.0;
    m_params.beauty.useSkinMask = true;
    m_params.beauty.autoDetectIfEmpty = false;
    m_params.textLayers.clear();
    m_params.watermark = watermark::WatermarkParams{};
    m_textLayers.clear();
    m_selectedTextIndex = -1;
    m_nextTextLayerId = 1;
    m_wmTextCacheKey = TextStampCacheKey{};
    m_wmTextPreviewStamp.reset();
    m_wmIconStamp.reset();
    m_wmIconName.clear();
    m_wmSourceType = 0;
    m_cropEditMode = false;
    m_curveChannel = 0;
    m_colorRangeIndex = 0;
    ++m_faceDetectSerial;
    m_faceDetecting = false;
    m_facesCacheDirty = true;
    updateFaceStatusText();
    ++m_faceBoxesRevision;

    // 重置撤销 / 重做历史，并以当前初始参数作为基线
    if (m_historyTimer) m_historyTimer->stop();
    m_history = HistoryStack{};
    m_historyPending = false;
    m_history.push(m_params);
    emit historyChanged();

    emit geometryChanged();
    emit cropChanged();
    emit cropEditModeChanged();
    emit detailChanged();
    emit toneChanged();
    emit colorChanged();
    emit curvesChanged();
    emit dehazeChanged();
    emit beautyChanged();
    emit faceListChanged();
    emit facesChanged();
    emit textLayerListChanged();
    emit selectedTextChanged();
    notifyTextOverlayUpdated();
    emit watermarkChanged();
    m_imageWidth = fullBuf.width();
    m_imageHeight = fullBuf.height();
    emit imageSizeChanged();
    emit originalChanged();
    refreshHistogram();
    requestPreview();
    // 载入图像后的首次渲染不计入历史
    if (m_historyTimer) m_historyTimer->stop();
    m_historyPending = false;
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

    // 导出前按全分辨率输出尺寸重新栅格化文字，确保与预览比例一致且边缘锐利
    AdjustParams exportParams = m_params;
    int fullW = 0, fullH = 0;
    geometry::computeOutputSize(m_pipeline.source().width(), m_pipeline.source().height(),
                                exportParams.geometry, fullW, fullH);
    const int fullRef = std::max(1, std::min(fullW, fullH));

    exportParams.textLayers.clear();
    exportParams.textLayers.reserve(m_textLayers.size());
    for (const auto &item : m_textLayers) {
        watermark::TextOverlayParams tp;
        tp.enabled = item.visible;
        tp.posX = item.posX;
        tp.posY = item.posY;
        tp.angle = item.angle;
        tp.opacity = item.opacity;
        if (item.visible && !item.content.trimmed().isEmpty()) {
            TextRenderOptions opts;
            opts.text = item.content;
            opts.fontFamily = item.fontFamily;
            opts.pixelSize = relativeSizeToPixels(item.fontSize, fullRef);
            opts.color = item.color;
            opts.bold = item.bold;
            opts.italic = item.italic;
            opts.shadowEnabled = item.shadow;
            tp.stamp = std::make_shared<ImageBuffer>(TextRenderer::rasterizeToBuffer(opts));
        }
        exportParams.textLayers.push_back(std::move(tp));
    }

    if (exportParams.watermark.enabled) {
        if (m_wmSourceType == 0) {
            exportParams.watermark.scaleStampToTarget = false;
            if (!m_wmText.trimmed().isEmpty()) {
                TextRenderOptions opts;
                opts.text = m_wmText;
                opts.fontFamily = m_wmFontFamily;
                opts.pixelSize = relativeSizeToPixels(m_wmFontSize, fullRef);
                opts.color = m_wmColor;
                opts.bold = m_wmBold;
                opts.italic = false;
                opts.shadowEnabled = false;
                exportParams.watermark.stamp =
                    std::make_shared<ImageBuffer>(TextRenderer::rasterizeToBuffer(opts));
            } else {
                exportParams.watermark.stamp.reset();
            }
        } else {
            exportParams.watermark.scaleStampToTarget = true;
            exportParams.watermark.stamp = m_wmIconStamp;
        }
    } else {
        exportParams.watermark.stamp.reset();
    }

    m_pipeline.setParams(exportParams);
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

    // 参数变化后延迟提交历史（拖动滑块期间会持续重置计时器，实现合并）
    scheduleHistoryCommit();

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

    // 在 GUI 线程更新预览印章缓存与叠加层包围盒，避免工作线程调用 QFont
    refreshPreviewStamps();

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

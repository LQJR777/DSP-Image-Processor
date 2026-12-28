#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

#include "core/Pipeline.h"

#include <atomic>
#include <memory>

namespace dsp {

class ImageProvider;

class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl previewUrl READ previewUrl NOTIFY previewUrlChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int previewVersion READ previewVersion NOTIFY previewVersionChanged)
    Q_PROPERTY(bool hasImage READ hasImage NOTIFY imageSizeChanged)
    Q_PROPERTY(int imageWidth READ imageWidth NOTIFY imageSizeChanged)
    Q_PROPERTY(int imageHeight READ imageHeight NOTIFY imageSizeChanged)
    Q_PROPERTY(int preCropWidth READ preCropWidth NOTIFY geometryChanged)
    Q_PROPERTY(int preCropHeight READ preCropHeight NOTIFY geometryChanged)

    // 光影参数
    Q_PROPERTY(double brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(double contrast READ contrast WRITE setContrast NOTIFY contrastChanged)

    // 构图与几何变换参数
    Q_PROPERTY(int quarterTurns READ quarterTurns NOTIFY geometryChanged)
    Q_PROPERTY(bool flipHorizontal READ flipHorizontal NOTIFY geometryChanged)
    Q_PROPERTY(bool flipVertical READ flipVertical NOTIFY geometryChanged)
    Q_PROPERTY(double freeAngle READ freeAngle WRITE setFreeAngle NOTIFY geometryChanged)
    Q_PROPERTY(bool expandCanvas READ expandCanvas WRITE setExpandCanvas NOTIFY geometryChanged)
    Q_PROPERTY(bool autoCropAfterRotate READ autoCropAfterRotate WRITE setAutoCropAfterRotate NOTIFY geometryChanged)
    Q_PROPERTY(double cropX READ cropX NOTIFY cropChanged)
    Q_PROPERTY(double cropY READ cropY NOTIFY cropChanged)
    Q_PROPERTY(double cropW READ cropW NOTIFY cropChanged)
    Q_PROPERTY(double cropH READ cropH NOTIFY cropChanged)
    Q_PROPERTY(bool cropApplied READ cropApplied NOTIFY cropChanged)
    Q_PROPERTY(bool cropEditMode READ cropEditMode WRITE setCropEditMode NOTIFY cropEditModeChanged)

    // 空间域细节处理参数
    Q_PROPERTY(int smoothMethod READ smoothMethod WRITE setSmoothMethod NOTIFY detailChanged)
    Q_PROPERTY(double gaussianSigma READ gaussianSigma WRITE setGaussianSigma NOTIFY detailChanged)
    Q_PROPERTY(int boxRadius READ boxRadius WRITE setBoxRadius NOTIFY detailChanged)
    Q_PROPERTY(double smoothStrength READ smoothStrength WRITE setSmoothStrength NOTIFY detailChanged)
    Q_PROPERTY(int sharpenMethod READ sharpenMethod WRITE setSharpenMethod NOTIFY detailChanged)
    Q_PROPERTY(double sharpenAmount READ sharpenAmount WRITE setSharpenAmount NOTIFY detailChanged)
    Q_PROPERTY(double usmRadius READ usmRadius WRITE setUsmRadius NOTIFY detailChanged)
    Q_PROPERTY(int usmThreshold READ usmThreshold WRITE setUsmThreshold NOTIFY detailChanged)
    Q_PROPERTY(int detailBorderMode READ detailBorderMode WRITE setDetailBorderMode NOTIFY detailChanged)
    Q_PROPERTY(bool detailActive READ detailActive NOTIFY detailChanged)

public:
    explicit AppController(QObject *parent = nullptr);

    void setImageProvider(ImageProvider *provider) noexcept { m_provider = provider; }

    QUrl previewUrl() const noexcept { return m_previewUrl; }
    bool busy() const noexcept { return m_busy; }
    int previewVersion() const noexcept { return m_previewVersion; }
    bool hasImage() const noexcept { return !m_pipeline.source().empty(); }
    int imageWidth() const noexcept { return m_imageWidth; }
    int imageHeight() const noexcept { return m_imageHeight; }
    int preCropWidth() const noexcept;
    int preCropHeight() const noexcept;

    double brightness() const noexcept { return m_params.brightness; }
    double contrast() const noexcept { return m_params.contrast; }
    void setBrightness(double v);
    void setContrast(double v);

    int quarterTurns() const noexcept { return m_params.geometry.quarterTurns; }
    bool flipHorizontal() const noexcept { return m_params.geometry.flipHorizontal; }
    bool flipVertical() const noexcept { return m_params.geometry.flipVertical; }
    double freeAngle() const noexcept { return m_params.geometry.freeAngle; }
    bool expandCanvas() const noexcept { return m_params.geometry.expandCanvas; }
    bool autoCropAfterRotate() const noexcept { return m_params.geometry.autoCropAfterRotate; }
    double cropX() const noexcept { return m_params.geometry.crop.x; }
    double cropY() const noexcept { return m_params.geometry.crop.y; }
    double cropW() const noexcept { return m_params.geometry.crop.width; }
    double cropH() const noexcept { return m_params.geometry.crop.height; }
    bool cropApplied() const noexcept { return m_params.geometry.cropEnabled; }
    bool cropEditMode() const noexcept { return m_cropEditMode; }

    void setFreeAngle(double angleDegrees);
    void setExpandCanvas(bool expand);
    void setAutoCropAfterRotate(bool autoCrop);
    void setCropEditMode(bool enabled);

    int smoothMethod() const noexcept { return static_cast<int>(m_params.detail.smoothMethod); }
    double gaussianSigma() const noexcept { return m_params.detail.gaussianSigma; }
    int boxRadius() const noexcept { return m_params.detail.boxRadius; }
    double smoothStrength() const noexcept { return m_params.detail.smoothStrength; }
    int sharpenMethod() const noexcept { return static_cast<int>(m_params.detail.sharpenMethod); }
    double sharpenAmount() const noexcept { return m_params.detail.sharpenAmount; }
    double usmRadius() const noexcept { return m_params.detail.usmRadius; }
    int usmThreshold() const noexcept { return m_params.detail.usmThreshold; }
    int detailBorderMode() const noexcept { return static_cast<int>(m_params.detail.borderMode); }
    bool detailActive() const noexcept { return !m_params.detail.isIdentity(); }

    void setSmoothMethod(int method);
    void setGaussianSigma(double sigma);
    void setBoxRadius(int radius);
    void setSmoothStrength(double strength);
    void setSharpenMethod(int method);
    void setSharpenAmount(double amount);
    void setUsmRadius(double radius);
    void setUsmThreshold(int threshold);
    void setDetailBorderMode(int mode);

    Q_INVOKABLE bool loadImage(const QString &fileUrl);
    Q_INVOKABLE bool saveImage(const QString &fileUrl);

    // 构图与几何变换交互接口
    Q_INVOKABLE void rotateLeft90();
    Q_INVOKABLE void rotateRight90();
    Q_INVOKABLE void toggleFlipHorizontal();
    Q_INVOKABLE void toggleFlipVertical();
    Q_INVOKABLE void setCropRect(double x, double y, double w, double h);
    Q_INVOKABLE void setCropAspectRatio(double aspectRatio);
    Q_INVOKABLE void applyCrop();
    Q_INVOKABLE void clearCrop();
    Q_INVOKABLE void resetGeometry();

    // 空间域细节处理交互接口
    Q_INVOKABLE void resetDetail();

    void requestPreview();

signals:
    void previewUrlChanged();
    void busyChanged();
    void previewVersionChanged();
    void imageSizeChanged();
    void brightnessChanged();
    void contrastChanged();
    void geometryChanged();
    void cropChanged();
    void cropEditModeChanged();
    void detailChanged();
    void errorOccurred(const QString &message);

private:
    void bumpPreviewUrl();
    void dispatchPreviewRender();
    void updateReportedImageSize();

    dsp::Pipeline m_pipeline;                           // 全分辨率管线（用于无损导出）
    std::shared_ptr<const ImageBuffer> m_previewSource; // 降采样预览缓冲（用于 60fps 实时交互）
    dsp::AdjustParams m_params;
    ImageProvider *m_provider = nullptr; // 由 QQmlApplicationEngine 管理生命周期
    QUrl m_previewUrl;
    int m_previewVersion = 0;
    int m_imageWidth = 0;
    int m_imageHeight = 0;
    bool m_busy = false;
    bool m_cropEditMode = false;
    bool m_renderInFlight = false; // 单飞调度：防止高频拖动挤爆线程池
    bool m_renderPending = false;  // 合并期间到达的新参数，当前帧结束后立即渲染最新帧
    std::uint64_t m_sourceGeneration = 0; // 切换新图像时递增，丢弃旧图异步回调
};

} // namespace dsp

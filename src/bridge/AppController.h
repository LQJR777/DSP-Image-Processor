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
    void errorOccurred(const QString &message);

private:
    void bumpPreviewUrl();

    dsp::Pipeline m_pipeline;
    dsp::AdjustParams m_params;
    ImageProvider *m_provider = nullptr; // 由 QQmlApplicationEngine 管理生命周期
    QUrl m_previewUrl;
    int m_previewVersion = 0;
    int m_imageWidth = 0;
    int m_imageHeight = 0;
    bool m_busy = false;
    bool m_cropEditMode = false;
    std::shared_ptr<std::atomic_bool> m_stale; // 标记旧任务失效，防止异步回调乱序覆盖
};

} // namespace dsp

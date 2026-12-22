#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

#include "core/Pipeline.h"

#include <memory>

namespace dsp {

class ImageProvider;

class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl previewUrl READ previewUrl NOTIFY previewUrlChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int previewVersion READ previewVersion NOTIFY previewVersionChanged)
    Q_PROPERTY(double brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(double contrast READ contrast WRITE setContrast NOTIFY contrastChanged)

public:
    explicit AppController(QObject *parent = nullptr);

    QUrl previewUrl() const noexcept { return m_previewUrl; }
    bool busy() const noexcept { return m_busy; }
    int previewVersion() const noexcept { return m_previewVersion; }
    double brightness() const noexcept { return m_params.brightness; }
    double contrast() const noexcept { return m_params.contrast; }
    void setBrightness(double v);
    void setContrast(double v);

    Q_INVOKABLE bool loadImage(const QString &fileUrl);
    Q_INVOKABLE bool saveImage(const QString &fileUrl);

    void requestPreview();

signals:
    void previewUrlChanged();
    void busyChanged();
    void previewVersionChanged();
    void brightnessChanged();
    void contrastChanged();
    void errorOccurred(const QString &message);

private:
    void bumpPreviewUrl();

    dsp::Pipeline m_pipeline;
    dsp::AdjustParams m_params;
    ImageProvider *m_provider = nullptr; // 由 QQmlApplicationEngine 管理生命周期
    QUrl m_previewUrl;
    int m_previewVersion = 0;
    bool m_busy = false;
    std::shared_ptr<std::atomic_bool> m_stale; // 标记旧任务失效，防止异步回调乱序覆盖
};

} // namespace dsp

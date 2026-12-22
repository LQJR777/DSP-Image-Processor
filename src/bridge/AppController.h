// ============================================================================
//  AppController.h —— QML 与 core 之间的控制器
//
//  职责：
//    * 向 QML 暴露 Q_PROPERTY（当前图像 URL、参数、是否处理中）与 Q_INVOKABLE；
//    * 管理 Undo / Redo（基于 core::HistoryStack）；
//    * 将去雾、美颜等计算密集型算法通过 QtConcurrent::run 放入后台线程，
//      完成后回到主线程更新 ImageProvider 与版本号。
// ============================================================================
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
    // 以下是脚手架阶段的示例参数，后续逐个补充各功能属性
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

    /// 加载图像文件（图像 I/O 使用 QImage，再转为 ImageBuffer）
    Q_INVOKABLE bool loadImage(const QString &fileUrl);
    /// 导出当前全分辨率处理结果到文件
    Q_INVOKABLE bool saveImage(const QString &fileUrl);

    /// 参数变化后触发重新计算（后台线程）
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
    ImageProvider *m_provider = nullptr; ///< 不拥有，生命周期由 main.cpp 管理
    QUrl m_previewUrl;
    int m_previewVersion = 0;
    bool m_busy = false;
    std::shared_ptr<std::atomic_bool> m_stale; ///< 标记过期任务，防止乱序覆盖
};

} // namespace dsp

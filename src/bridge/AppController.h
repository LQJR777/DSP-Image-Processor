#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include "core/Pipeline.h"

#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

class QTimer;

namespace dsp {

class ImageProvider;

class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl previewUrl READ previewUrl NOTIFY previewUrlChanged)
    Q_PROPERTY(QUrl originalPreviewUrl READ originalPreviewUrl NOTIFY originalChanged)
    Q_PROPERTY(bool hasOriginal READ hasOriginal NOTIFY originalChanged)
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
    Q_PROPERTY(double exposure READ exposure WRITE setExposure NOTIFY toneChanged)
    Q_PROPERTY(bool histogramEqualize READ histogramEqualize WRITE setHistogramEqualize NOTIFY toneChanged)
    Q_PROPERTY(bool toneActive READ toneActive NOTIFY toneChanged)

    // 色彩调节参数
    Q_PROPERTY(double saturation READ saturation WRITE setSaturation NOTIFY colorChanged)
    Q_PROPERTY(double temperature READ temperature WRITE setTemperature NOTIFY colorChanged)
    Q_PROPERTY(double tint READ tint WRITE setTint NOTIFY colorChanged)
    Q_PROPERTY(bool colorActive READ colorActive NOTIFY colorChanged)
    Q_PROPERTY(int colorRangeIndex READ colorRangeIndex WRITE setColorRangeIndex NOTIFY colorChanged)
    Q_PROPERTY(double rangeHueShift READ rangeHueShift WRITE setRangeHueShift NOTIFY colorChanged)
    Q_PROPERTY(double rangeSaturation READ rangeSaturation WRITE setRangeSaturation NOTIFY colorChanged)
    Q_PROPERTY(double rangeLuminance READ rangeLuminance WRITE setRangeLuminance NOTIFY colorChanged)

    // 曲线调整参数
    Q_PROPERTY(int curveChannel READ curveChannel WRITE setCurveChannel NOTIFY curvesChanged)
    Q_PROPERTY(int curveMethod READ curveMethod WRITE setCurveMethod NOTIFY curvesChanged)
    Q_PROPERTY(bool curvesEnabled READ curvesEnabled WRITE setCurvesEnabled NOTIFY curvesChanged)
    Q_PROPERTY(bool curvesActive READ curvesActive NOTIFY curvesChanged)

    // 图像去雾参数
    Q_PROPERTY(double dehazeStrength READ dehazeStrength WRITE setDehazeStrength NOTIFY dehazeChanged)
    Q_PROPERTY(bool dehazeActive READ dehazeActive NOTIFY dehazeChanged)

    // 直方图数据版本号（QML 面板据此重新读取直方图数组）
    Q_PROPERTY(int histogramRevision READ histogramRevision NOTIFY histogramChanged)

    // 撤销 / 重做状态
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)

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

    // 可用字体列表
    Q_PROPERTY(QStringList availableFonts READ availableFonts CONSTANT)

    // 文字工具参数（支持多文本框独立编辑）
    Q_PROPERTY(int textLayerCount READ textLayerCount NOTIFY textLayerListChanged)
    Q_PROPERTY(int selectedTextIndex READ selectedTextIndex WRITE setSelectedTextIndex NOTIFY selectedTextChanged)
    Q_PROPERTY(bool hasSelectedText READ hasSelectedText NOTIFY selectedTextChanged)
    Q_PROPERTY(int textRevision READ textRevision NOTIFY textOverlayChanged)
    Q_PROPERTY(bool textVisible READ textVisible WRITE setTextVisible NOTIFY textOverlayChanged)
    Q_PROPERTY(QString textContent READ textContent WRITE setTextContent NOTIFY textOverlayChanged)
    Q_PROPERTY(QString textFontFamily READ textFontFamily WRITE setTextFontFamily NOTIFY textOverlayChanged)
    Q_PROPERTY(int textFontSize READ textFontSize WRITE setTextFontSize NOTIFY textOverlayChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY textOverlayChanged)
    Q_PROPERTY(bool textBold READ textBold WRITE setTextBold NOTIFY textOverlayChanged)
    Q_PROPERTY(bool textItalic READ textItalic WRITE setTextItalic NOTIFY textOverlayChanged)
    Q_PROPERTY(bool textShadow READ textShadow WRITE setTextShadow NOTIFY textOverlayChanged)
    Q_PROPERTY(double textPosX READ textPosX NOTIFY textOverlayChanged)
    Q_PROPERTY(double textPosY READ textPosY NOTIFY textOverlayChanged)
    Q_PROPERTY(double textAngle READ textAngle WRITE setTextAngle NOTIFY textOverlayChanged)
    Q_PROPERTY(double textOpacity READ textOpacity WRITE setTextOpacity NOTIFY textOverlayChanged)

    // 可见水印参数
    Q_PROPERTY(bool wmEnabled READ wmEnabled WRITE setWmEnabled NOTIFY watermarkChanged)
    Q_PROPERTY(int wmSourceType READ wmSourceType WRITE setWmSourceType NOTIFY watermarkChanged)
    Q_PROPERTY(int wmMode READ wmMode WRITE setWmMode NOTIFY watermarkChanged)
    Q_PROPERTY(QString wmText READ wmText WRITE setWmText NOTIFY watermarkChanged)
    Q_PROPERTY(QString wmFontFamily READ wmFontFamily WRITE setWmFontFamily NOTIFY watermarkChanged)
    Q_PROPERTY(int wmFontSize READ wmFontSize WRITE setWmFontSize NOTIFY watermarkChanged)
    Q_PROPERTY(QColor wmColor READ wmColor WRITE setWmColor NOTIFY watermarkChanged)
    Q_PROPERTY(bool wmBold READ wmBold WRITE setWmBold NOTIFY watermarkChanged)
    Q_PROPERTY(QString wmIconName READ wmIconName NOTIFY watermarkChanged)
    Q_PROPERTY(bool wmHasIcon READ wmHasIcon NOTIFY watermarkChanged)
    Q_PROPERTY(double wmIconScale READ wmIconScale WRITE setWmIconScale NOTIFY watermarkChanged)
    Q_PROPERTY(double wmPosX READ wmPosX NOTIFY watermarkChanged)
    Q_PROPERTY(double wmPosY READ wmPosY NOTIFY watermarkChanged)
    Q_PROPERTY(double wmAngle READ wmAngle WRITE setWmAngle NOTIFY watermarkChanged)
    Q_PROPERTY(double wmOpacity READ wmOpacity WRITE setWmOpacity NOTIFY watermarkChanged)
    Q_PROPERTY(double wmSpacingX READ wmSpacingX WRITE setWmSpacingX NOTIFY watermarkChanged)
    Q_PROPERTY(double wmSpacingY READ wmSpacingY WRITE setWmSpacingY NOTIFY watermarkChanged)
    Q_PROPERTY(bool wmStagger READ wmStagger WRITE setWmStagger NOTIFY watermarkChanged)
    Q_PROPERTY(double wmBoxNormW READ wmBoxNormW NOTIFY overlayBoundsChanged)
    Q_PROPERTY(double wmBoxNormH READ wmBoxNormH NOTIFY overlayBoundsChanged)

    // 人脸检测与局部美颜参数
    Q_PROPERTY(bool beautyEnabled READ beautyEnabled WRITE setBeautyEnabled NOTIFY beautyChanged)
    Q_PROPERTY(double beautySmooth READ beautySmooth WRITE setBeautySmooth NOTIFY beautyChanged)
    Q_PROPERTY(double beautyWhitening READ beautyWhitening WRITE setBeautyWhitening NOTIFY beautyChanged)
    Q_PROPERTY(double beautyRosy READ beautyRosy WRITE setBeautyRosy NOTIFY beautyChanged)
    Q_PROPERTY(bool beautyUseSkinMask READ beautyUseSkinMask WRITE setBeautyUseSkinMask NOTIFY beautyChanged)
    Q_PROPERTY(bool showFaceBoxes READ showFaceBoxes WRITE setShowFaceBoxes NOTIFY beautyChanged)
    Q_PROPERTY(bool faceDetecting READ faceDetecting NOTIFY facesChanged)
    Q_PROPERTY(int faceCount READ faceCount NOTIFY faceListChanged)
    Q_PROPERTY(QString faceDetectStatus READ faceDetectStatus NOTIFY facesChanged)
    Q_PROPERTY(int faceBoxesRevision READ faceBoxesRevision NOTIFY facesChanged)

public:
    explicit AppController(QObject *parent = nullptr);

    void setImageProvider(ImageProvider *provider) noexcept { m_provider = provider; }

    QUrl previewUrl() const noexcept { return m_previewUrl; }
    QUrl originalPreviewUrl() const noexcept
    {
        if (m_pipeline.source().empty()) return QUrl();
        return QUrl(QStringLiteral("image://processor/original?v=%1").arg(m_originalVersion));
    }
    bool hasOriginal() const noexcept { return !m_pipeline.source().empty(); }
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

    double exposure() const noexcept { return m_params.exposure; }
    bool histogramEqualize() const noexcept { return m_params.histogramEqualize; }
    bool toneActive() const noexcept
    {
        return std::fabs(m_params.brightness) > 1e-6 || std::fabs(m_params.exposure) > 1e-6 ||
               std::fabs(m_params.contrast) > 1e-6 || m_params.histogramEqualize;
    }
    void setExposure(double v);
    void setHistogramEqualize(bool enabled);

    double saturation() const noexcept { return m_params.color.saturation; }
    double temperature() const noexcept { return m_params.color.temperature; }
    double tint() const noexcept { return m_params.color.tint; }
    bool colorActive() const noexcept { return !m_params.color.isIdentity(); }
    int colorRangeIndex() const noexcept { return m_colorRangeIndex; }
    double rangeHueShift() const noexcept
    {
        return m_params.color.hsl[static_cast<std::size_t>(m_colorRangeIndex)].hueShift;
    }
    double rangeSaturation() const noexcept
    {
        return m_params.color.hsl[static_cast<std::size_t>(m_colorRangeIndex)].saturation;
    }
    double rangeLuminance() const noexcept
    {
        return m_params.color.hsl[static_cast<std::size_t>(m_colorRangeIndex)].luminance;
    }
    void setSaturation(double v);
    void setTemperature(double v);
    void setTint(double v);
    void setColorRangeIndex(int index);
    void setRangeHueShift(double v);
    void setRangeSaturation(double v);
    void setRangeLuminance(double v);

    int curveChannel() const noexcept { return m_curveChannel; }
    int curveMethod() const noexcept { return static_cast<int>(m_params.curves.method); }
    bool curvesEnabled() const noexcept { return m_params.curves.enabled; }
    bool curvesActive() const noexcept { return !m_params.curves.isIdentity(); }
    void setCurveChannel(int channel);
    void setCurveMethod(int method);
    void setCurvesEnabled(bool enabled);

    double dehazeStrength() const noexcept { return m_params.dehaze; }
    bool dehazeActive() const noexcept { return m_params.dehaze > 1e-6; }
    void setDehazeStrength(double v);

    int histogramRevision() const noexcept { return m_histogramRevision; }

    bool canUndo() const noexcept;
    bool canRedo() const noexcept;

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

    QStringList availableFonts() const noexcept { return m_availableFonts; }

    // 文字工具多图层读写接口
    int textLayerCount() const noexcept { return static_cast<int>(m_textLayers.size()); }
    int selectedTextIndex() const noexcept { return m_selectedTextIndex; }
    bool hasSelectedText() const noexcept
    {
        return m_selectedTextIndex >= 0 && m_selectedTextIndex < static_cast<int>(m_textLayers.size());
    }
    int textRevision() const noexcept { return m_textRevision; }

    bool textVisible() const noexcept;
    QString textContent() const;
    QString textFontFamily() const;
    int textFontSize() const noexcept;
    QColor textColor() const noexcept;
    bool textBold() const noexcept;
    bool textItalic() const noexcept;
    bool textShadow() const noexcept;
    double textPosX() const noexcept;
    double textPosY() const noexcept;
    double textAngle() const noexcept;
    double textOpacity() const noexcept;

    void setSelectedTextIndex(int index);
    void setTextVisible(bool visible);
    void setTextContent(const QString &content);
    void setTextFontFamily(const QString &family);
    void setTextFontSize(int size);
    void setTextColor(const QColor &color);
    void setTextBold(bool bold);
    void setTextItalic(bool italic);
    void setTextShadow(bool shadow);
    void setTextAngle(double angle);
    void setTextOpacity(double opacity);

    // 可见水印读写接口
    bool wmEnabled() const noexcept { return m_params.watermark.enabled; }
    int wmSourceType() const noexcept { return m_wmSourceType; }
    int wmMode() const noexcept { return static_cast<int>(m_params.watermark.mode); }
    QString wmText() const noexcept { return m_wmText; }
    QString wmFontFamily() const noexcept { return m_wmFontFamily; }
    int wmFontSize() const noexcept { return m_wmFontSize; }
    QColor wmColor() const noexcept { return m_wmColor; }
    bool wmBold() const noexcept { return m_wmBold; }
    QString wmIconName() const noexcept { return m_wmIconName; }
    bool wmHasIcon() const noexcept { return m_wmIconStamp && !m_wmIconStamp->empty(); }
    double wmIconScale() const noexcept { return m_params.watermark.targetScale; }
    double wmPosX() const noexcept { return m_params.watermark.posX; }
    double wmPosY() const noexcept { return m_params.watermark.posY; }
    double wmAngle() const noexcept { return m_params.watermark.angle; }
    double wmOpacity() const noexcept { return m_params.watermark.opacity; }
    double wmSpacingX() const noexcept { return m_params.watermark.spacingX; }
    double wmSpacingY() const noexcept { return m_params.watermark.spacingY; }
    bool wmStagger() const noexcept { return m_params.watermark.stagger; }
    double wmBoxNormW() const noexcept { return m_wmBoxNormW; }
    double wmBoxNormH() const noexcept { return m_wmBoxNormH; }

    void setWmEnabled(bool enabled);
    void setWmSourceType(int sourceType);
    void setWmMode(int mode);
    void setWmText(const QString &text);
    void setWmFontFamily(const QString &family);
    void setWmFontSize(int size);
    void setWmColor(const QColor &color);
    void setWmBold(bool bold);
    void setWmIconScale(double scale);
    void setWmAngle(double angle);
    void setWmOpacity(double opacity);
    void setWmSpacingX(double spacing);
    void setWmSpacingY(double spacing);
    void setWmStagger(bool stagger);

    // 人脸美颜读写接口
    bool beautyEnabled() const noexcept { return m_params.beauty.enabled; }
    double beautySmooth() const noexcept { return m_params.beauty.skinSmooth; }
    double beautyWhitening() const noexcept { return m_params.beauty.whitening; }
    double beautyRosy() const noexcept { return m_params.beauty.rosy; }
    bool beautyUseSkinMask() const noexcept { return m_params.beauty.useSkinMask; }
    bool showFaceBoxes() const noexcept { return m_showFaceBoxes; }
    bool faceDetecting() const noexcept { return m_faceDetecting; }
    int faceCount() const noexcept { return static_cast<int>(m_params.beauty.faces.size()); }
    QString faceDetectStatus() const noexcept { return m_faceDetectStatus; }
    int faceBoxesRevision() const noexcept { return m_faceBoxesRevision; }

    void setBeautyEnabled(bool enabled);
    void setBeautySmooth(double smooth);
    void setBeautyWhitening(double whitening);
    void setBeautyRosy(double rosy);
    void setBeautyUseSkinMask(bool useSkinMask);
    void setShowFaceBoxes(bool show);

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

    // 光影 / 色彩 / 曲线 / 去雾交互接口
    Q_INVOKABLE void resetTone();
    Q_INVOKABLE void resetColor();
    Q_INVOKABLE void resetCurves();
    Q_INVOKABLE void resetDehaze();
    Q_INVOKABLE QVariantList curvePoints(int channel) const;
    Q_INVOKABLE void setCurvePoints(int channel, const QVariantList &points);
    // 当前通道的 256 级曲线查找表（供曲线面板平滑绘制）
    Q_INVOKABLE QVariantList curveLUT(int channel) const;

    // 撤销 / 重做
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // 直方图数据接口（供 QML 面板绘制）
    Q_INVOKABLE QVariantList histogramR() const;
    Q_INVOKABLE QVariantList histogramG() const;
    Q_INVOKABLE QVariantList histogramB() const;
    Q_INVOKABLE QVariantList histogramLuma() const;
    Q_INVOKABLE void refreshHistogram();

    // 文字工具与可见水印交互接口
    Q_INVOKABLE void addTextLayer();
    Q_INVOKABLE void removeTextLayer(int index);
    Q_INVOKABLE void setTextLayerVisible(int index, bool visible);
    Q_INVOKABLE void setTextLayerPosition(int index, double x, double y);
    Q_INVOKABLE void setTextPosition(double x, double y);
    Q_INVOKABLE QVariantMap textLayerInfo(int index) const;
    Q_INVOKABLE void clearTextLayers();
    Q_INVOKABLE void resetTextOverlay();
    Q_INVOKABLE bool loadWatermarkIcon(const QString &fileUrl);
    Q_INVOKABLE void useBuiltinWatermarkIcon();
    Q_INVOKABLE void setWmPosition(double x, double y);
    Q_INVOKABLE void resetWatermark();

    // 人脸检测与局部美颜交互接口
    Q_INVOKABLE void detectFacesNow();
    Q_INVOKABLE void addManualFaceRegion();
    Q_INVOKABLE void updateFaceRect(int index, double x, double y, double w, double h);
    Q_INVOKABLE void removeFaceRect(int index);
    Q_INVOKABLE QVariantMap faceRectInfo(int index) const;
    Q_INVOKABLE void resetBeauty();

    void requestPreview();

signals:
    void previewUrlChanged();
    void originalChanged();
    void busyChanged();
    void previewVersionChanged();
    void imageSizeChanged();
    void brightnessChanged();
    void contrastChanged();
    void geometryChanged();
    void cropChanged();
    void cropEditModeChanged();
    void detailChanged();
    void toneChanged();
    void colorChanged();
    void curvesChanged();
    void dehazeChanged();
    void histogramChanged();
    void historyChanged();
    void textLayerListChanged();
    void selectedTextChanged();
    void textOverlayChanged();
    void watermarkChanged();
    void overlayBoundsChanged();
    void beautyChanged();
    void faceListChanged();
    void facesChanged();
    void errorOccurred(const QString &message);

private:
    struct TextStampCacheKey {
        QString text;
        QString fontFamily;
        int pixelSize = 0;
        QRgb colorRgba = 0;
        bool bold = false;
        bool italic = false;
        bool shadow = false;

        bool operator==(const TextStampCacheKey &o) const noexcept
        {
            return pixelSize == o.pixelSize && colorRgba == o.colorRgba &&
                   bold == o.bold && italic == o.italic && shadow == o.shadow &&
                   text == o.text && fontFamily == o.fontFamily;
        }
    };

    struct TextLayerItem {
        int id = 0;
        bool visible = true;
        QString content;
        QString fontFamily;
        int fontSize = 56;
        QColor color = QColor(255, 255, 255);
        bool bold = false;
        bool italic = false;
        bool shadow = true;
        double posX = 0.5;
        double posY = 0.5;
        double angle = 0.0;
        double opacity = 100.0;

        TextStampCacheKey cacheKey;
        std::shared_ptr<const ImageBuffer> previewStamp;
        double boxNormW = 0.0;
        double boxNormH = 0.0;
    };

    void initAvailableFonts();
    void bumpPreviewUrl();
    void dispatchPreviewRender();
    void updateReportedImageSize();
    void refreshPreviewStamps();
    void updateOverlayBounds(int canvasW, int canvasH);
    void notifyTextOverlayUpdated();
    void markFacesDirty();
    void updateFaceStatusText();
    std::vector<tone::CurvePoint> &curveVector(int channel);
    const std::vector<tone::CurvePoint> &curveVector(int channel) const;
    QVariantList histogramToList(const std::uint32_t bins[256]) const;

    // 撤销 / 重做：参数变化后延迟合并提交，避免拖动滑块产生海量历史
    void scheduleHistoryCommit();
    void commitHistoryNow();
    void restoreParamsFromHistory(const AdjustParams &params);

    dsp::Pipeline m_pipeline;                           // 全分辨率管线（用于无损导出）
    std::shared_ptr<const ImageBuffer> m_previewSource; // 降采样预览缓冲（用于 60fps 实时交互）
    dsp::AdjustParams m_params;
    int m_curveChannel = 0;        // 当前编辑的曲线通道 0=RGB 1=R 2=G 3=B
    int m_colorRangeIndex = 0;     // 当前选中的 HSL 色相区间 0..7
    tone::Histogram m_histogram;   // 缓存的预览直方图
    int m_histogramRevision = 0;   // 直方图版本号，QML 据此重绘
    HistoryStack m_history;        // 参数快照历史栈（撤销 / 重做）
    bool m_historyPending = false; // 是否有尚未提交的参数变化
    QTimer *m_historyTimer = nullptr; // 合并连续变化的单次定时器
    ImageProvider *m_provider = nullptr; // 由 QQmlApplicationEngine 管理生命周期
    QUrl m_previewUrl;
    int m_previewVersion = 0;
    int m_originalVersion = 0;
    int m_imageWidth = 0;
    int m_imageHeight = 0;
    bool m_busy = false;
    bool m_cropEditMode = false;
    bool m_renderInFlight = false; // 单飞调度：防止高频拖动挤爆线程池
    bool m_renderPending = false;  // 合并期间到达的新参数，当前帧结束后立即渲染最新帧
    std::uint64_t m_sourceGeneration = 0; // 切换新图像时递增，丢弃旧图异步回调

    // 字体与多文本框状态（UI 元数据；实际位图在 GUI 线程按目标分辨率缓存生成）
    QStringList m_availableFonts;
    std::vector<TextLayerItem> m_textLayers;
    int m_selectedTextIndex = -1;
    int m_nextTextLayerId = 1;
    int m_textRevision = 0;

    // 可见水印状态
    int m_wmSourceType = 0; // 0=文字水印, 1=图标水印
    QString m_wmText = QStringLiteral("© DSP Image Processor");
    QString m_wmFontFamily;
    int m_wmFontSize = 34;
    QColor m_wmColor = QColor(255, 255, 255);
    bool m_wmBold = false;
    TextStampCacheKey m_wmTextCacheKey;
    std::shared_ptr<const ImageBuffer> m_wmTextPreviewStamp;
    QString m_wmIconName;
    std::shared_ptr<const ImageBuffer> m_wmIconStamp;
    double m_wmBoxNormW = 0.0;
    double m_wmBoxNormH = 0.0;

    // 人脸检测与美颜状态
    bool m_showFaceBoxes = true;
    bool m_faceDetecting = false;
    bool m_facesCacheDirty = true;
    QString m_faceDetectStatus = QStringLiteral("尚未检测人脸");
    int m_faceBoxesRevision = 0;
    std::uint64_t m_faceDetectSerial = 0;
};

} // namespace dsp

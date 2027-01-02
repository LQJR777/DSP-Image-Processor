#include "core/Pipeline.h"

namespace dsp {

ImageBuffer Pipeline::apply() const
{
    return applyTo(m_source, m_params);
}

ImageBuffer Pipeline::applyTo(const ImageBuffer &source, const AdjustParams &params)
{
    if (source.empty()) return {};

    // 1. 构图与几何变换（旋转、翻转、裁剪）
    ImageBuffer result = geometry::applyGeometry(source, params.geometry);

    // 2. 光影调色 + 曲线 + 直方图均衡（LUT 查表，仅处理 RGB）
    result = tone::applyTone(result, params.brightness, params.exposure, params.contrast,
                             params.histogramEqualize, params.curves);

    // 3. 色彩调节（饱和度 / 色温 / 色调 / HSL 八色区分色）
    result = coloradjust::applyColor(result, params.color);

    // 4. 空间域细节处理（先平滑降噪、后锐化增强）
    if (!params.detail.isIdentity()) {
        result = filter::applyDetail(result, params.detail);
    }

    // 5. 图像去雾（暗通道先验 + 导向滤波优化透射率）
    if (params.dehaze > 1e-6) {
        result = dehaze::applyDehaze(result, params.dehaze);
    }

    // 6. 人脸检测与局部美颜（仅作用于检测到的人脸掩码内，背景零改动）
    if (params.beauty.isActive()) {
        beauty::applyFaceBeautyInPlace(result, params.beauty);
    }

    // 7. 文字工具（多文本框顺序叠加）与可见水印（置管线末段，避免被滤波模糊或被裁剪破坏排版）
    if (!params.textLayers.empty()) {
        watermark::applyTextOverlaysInPlace(result, params.textLayers);
    }
    if (params.watermark.isActive()) {
        watermark::applyWatermarkInPlace(result, params.watermark);
    }
    return result;
}

void HistoryStack::push(const AdjustParams &p)
{
    if (m_index + 1 < static_cast<int>(m_items.size()))
        m_items.resize(static_cast<std::size_t>(m_index) + 1);
    m_items.push_back(p);
    m_index = static_cast<int>(m_items.size()) - 1;
}

bool HistoryStack::undo(AdjustParams &out)
{
    if (!canUndo()) return false;
    --m_index;
    out = m_items[static_cast<std::size_t>(m_index)];
    return true;
}

bool HistoryStack::redo(AdjustParams &out)
{
    if (!canRedo()) return false;
    ++m_index;
    out = m_items[static_cast<std::size_t>(m_index)];
    return true;
}

} // namespace dsp

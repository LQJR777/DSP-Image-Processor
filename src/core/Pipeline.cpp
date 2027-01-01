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

    // TODO: 接入光影调色、曲线、色彩调节（成员 A 模块）

    // 2. 空间域细节处理（先平滑降噪、后锐化增强）
    if (!params.detail.isIdentity()) {
        result = filter::applyDetail(result, params.detail);
    }

    // TODO: 接入图像去雾（成员 A 模块）

    // 3. 人脸检测与局部美颜（仅作用于检测到的人脸掩码内，背景零改动）
    if (params.beauty.isActive()) {
        beauty::applyFaceBeautyInPlace(result, params.beauty);
    }

    // 4. 文字工具（多文本框顺序叠加）与可见水印（置管线末段，避免被滤波模糊或被裁剪破坏排版）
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

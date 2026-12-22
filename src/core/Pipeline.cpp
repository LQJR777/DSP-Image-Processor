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

    // TODO: 按顺序接入后续处理模块（光影调色、曲线、色彩、滤波、去雾、美颜）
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

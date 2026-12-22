// ============================================================================
//  Pipeline.cpp —— 管线与历史栈实现（脚手架阶段）
// ============================================================================
#include "core/Pipeline.h"

namespace dsp {

ImageBuffer Pipeline::apply() const
{
    // TODO: 按参数顺序调用各算法模块，当前仅返回原图副本
    return m_source;
}

void HistoryStack::push(const AdjustParams &p)
{
    // 压入新状态时，丢弃“重做”分支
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

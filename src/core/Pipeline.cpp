#include "core/Pipeline.h"

namespace dsp {

ImageBuffer Pipeline::apply() const
{
    // TODO: 接入实际处理算法
    return m_source;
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

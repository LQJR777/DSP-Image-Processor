// ============================================================================
//  Pipeline.h —— 非破坏性图像处理管线与参数管理（纯标准 C++）
//
//  设计思路：原始图像（m_source）永不被修改；所有调节以“参数”形式保存，
//  每次预览/导出时由 apply() 按固定顺序重新计算，天然支持 Undo/Redo
//  （Undo/Redo 本质是对参数栈的压入/弹出）。
// ============================================================================
#pragma once

#include "core/ImageBuffer.h"

#include <vector>

namespace dsp {

/// 管线参数（后续每个算法由负责成员在此扩展字段）
struct AdjustParams {
    // ---- 光影 ----
    double brightness = 0.0;   ///< 亮度   [-100, 100]
    double exposure = 0.0;     ///< 曝光   [-100, 100]
    double contrast = 0.0;     ///< 对比度 [-100, 100]

    // ---- 细节 ----
    double sharpen = 0.0;      ///< 锐化强度 [0, 100]
    double smooth = 0.0;       ///< 平滑强度 [0, 100]

    // ---- 高级（占位，待实现）----
    double dehaze = 0.0;       ///< 去雾强度 [0, 100]
    double skinSmooth = 0.0;   ///< 美颜磨皮 [0, 100]
};

class Pipeline {
public:
    void setSource(const ImageBuffer &source) { m_source = source; }
    const ImageBuffer &source() const noexcept { return m_source; }

    void setParams(const AdjustParams &p) { m_params = p; }
    const AdjustParams &params() const noexcept { return m_params; }

    /// 按固定顺序执行当前参数，返回处理结果。
    /// TODO: 待各算法模块就绪后在此串接：
    ///   LUT 调色 -> 曲线 -> 锐化/平滑 -> 去雾 -> 美颜
    ImageBuffer apply() const;

private:
    ImageBuffer m_source;
    AdjustParams m_params;
};

/// 参数历史栈，用于 Undo / Redo
class HistoryStack {
public:
    void push(const AdjustParams &p);
    bool canUndo() const noexcept { return m_index > 0; }
    bool canRedo() const noexcept
    {
        return m_index + 1 < static_cast<int>(m_items.size());
    }
    /// 返回 true 表示成功回退
    bool undo(AdjustParams &out);
    bool redo(AdjustParams &out);

private:
    std::vector<AdjustParams> m_items;
    int m_index = -1;
};

} // namespace dsp

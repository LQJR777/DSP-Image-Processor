#pragma once

#include "core/ImageBuffer.h"
#include "core/advanced/Dehaze.h"
#include "core/advanced/FaceBeauty.h"
#include "core/advanced/Watermark.h"
#include "core/basic/ColorAdjust.h"
#include "core/basic/Geometry.h"
#include "core/basic/SpatialFilter.h"
#include "core/basic/Tone.h"

#include <vector>

namespace dsp {

struct AdjustParams {
    // 构图与几何变换
    geometry::GeometryParams geometry;

    // 光影 [-100, 100]
    double brightness = 0.0;
    double exposure = 0.0;
    double contrast = 0.0;

    // 曲线与直方图均衡（成员 A 模块）
    tone::CurvesParams curves;
    bool histogramEqualize = false;

    // 色彩调节（饱和度 / 色温 / 色调 / HSL 分色）
    coloradjust::ColorParams color;

    // 细节（空间域平滑与锐化）
    filter::DetailParams detail;

    // 去雾强度 [0, 100]
    double dehaze = 0.0;

    // 人脸检测与局部美颜
    beauty::BeautyParams beauty;

    // 文字工具（支持多文本框按顺序叠加）与可见水印
    std::vector<watermark::TextOverlayParams> textLayers;
    watermark::WatermarkParams watermark;
};

// 非破坏性处理管线：保留原图，按当前参数重新计算输出
class Pipeline {
public:
    void setSource(const ImageBuffer &source) { m_source = source; }
    const ImageBuffer &source() const noexcept { return m_source; }

    void setParams(const AdjustParams &p) { m_params = p; }
    const AdjustParams &params() const noexcept { return m_params; }

    // TODO: 按顺序接入各处理模块（调色、曲线、滤波、去雾、美颜）
    ImageBuffer apply() const;
    static ImageBuffer applyTo(const ImageBuffer &source, const AdjustParams &params);

private:
    ImageBuffer m_source;
    AdjustParams m_params;
};

// 撤销 / 重做历史栈
class HistoryStack {
public:
    void push(const AdjustParams &p);
    bool canUndo() const noexcept { return m_index > 0; }
    bool canRedo() const noexcept
    {
        return m_index + 1 < static_cast<int>(m_items.size());
    }
    bool undo(AdjustParams &out);
    bool redo(AdjustParams &out);

private:
    std::vector<AdjustParams> m_items;
    int m_index = -1;
};

} // namespace dsp

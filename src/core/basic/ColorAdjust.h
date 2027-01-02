#pragma once

#include "core/ImageBuffer.h"

namespace dsp {
namespace coloradjust {

// HSL 分色的单个色相区间参数（作用于指定色相附近的像素）
struct HslRange {
    double hueShift = 0.0;   // 色相偏移（度，[-30, +30]）
    double saturation = 0.0; // 饱和度增益（%，[-100, +100]）
    double luminance = 0.0;  // 明度增益（%，[-100, +100]）
};

// 色彩调节参数（饱和度 / 色温 / 色调 + HSL 八色区分色）
struct ColorParams {
    double saturation = 0.0;  // 全局饱和度 [-100, 100]
    double temperature = 0.0; // 色温（暖 / 冷）[-100, 100]
    double tint = 0.0;        // 色调（品红 / 绿）[-100, 100]

    // 八色区：红 / 橙 / 黄 / 绿 / 青 / 蓝 / 紫 / 品红
    HslRange hsl[8];

    bool isIdentity() const noexcept;
};

// 应用色彩调节（饱和度 / 色温 / 色调 / HSL 分色，仅处理 RGB，保留 Alpha）
ImageBuffer applyColor(const ImageBuffer &src, const ColorParams &params);

} // namespace coloradjust
} // namespace dsp

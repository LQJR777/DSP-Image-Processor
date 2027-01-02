#pragma once

#include "core/ImageBuffer.h"

namespace dsp {
namespace dehaze {

// 图像去雾（暗通道先验 + 导向滤波优化透射率）
// strength: 去雾强度 [0, 100]，0 表示不处理
// omega:    雾保留系数，默认 0.95（越小去雾越彻底）
// t0:       透射率下限，默认 0.1（避免除零与天空区过度增强）
ImageBuffer applyDehaze(const ImageBuffer &src, double strength,
                        double omega = 0.95, double t0 = 0.1);

} // namespace dehaze
} // namespace dsp

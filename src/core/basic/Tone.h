#pragma once

#include "core/ImageBuffer.h"

#include <cstdint>
#include <vector>

namespace dsp {
namespace tone {

// 曲线插值方式
enum class CurveMethod {
    Linear = 0, // 分段线性插值
    Spline = 1  // 三次样条插值
};

// 曲线通道（RGB 主曲线 + R/G/B 单通道曲线）
enum class CurveChannel {
    RGB = 0,
    Red = 1,
    Green = 2,
    Blue = 3
};

// 曲线控制点（x / y 均为归一化 [0, 1]）
struct CurvePoint {
    double x = 0.0;
    double y = 0.0;
};

// 曲线调整参数
struct CurvesParams {
    bool enabled = false;
    CurveMethod method = CurveMethod::Spline;
    std::vector<CurvePoint> rgb;   // RGB 主曲线
    std::vector<CurvePoint> red;   // R 通道曲线
    std::vector<CurvePoint> green; // G 通道曲线
    std::vector<CurvePoint> blue;  // B 通道曲线

    bool isIdentity() const noexcept;
};

// 直方图统计（RGB 与亮度各 256 级）
struct Histogram {
    std::uint32_t r[256] = {0};
    std::uint32_t g[256] = {0};
    std::uint32_t b[256] = {0};
    std::uint32_t luma[256] = {0};
};

// 由控制点构建 256 级曲线查找表（分段线性或三次样条插值）
std::vector<std::uint8_t> buildCurveLUT(const std::vector<CurvePoint> &points,
                                        CurveMethod method);

// 统计整幅图像直方图
Histogram computeHistogram(const ImageBuffer &src);

// 亮度通道直方图均衡化（YCbCr 空间，保持色度不变，仅拉伸亮度）
ImageBuffer equalizeHistogram(const ImageBuffer &src);

// 光影调色：亮度 / 曝光 / 对比度（LUT 查表）+ 曲线 + 直方图均衡
// 处理顺序：LUT 光影调整 -> RGB / 单通道曲线 -> 直方图均衡化
ImageBuffer applyTone(const ImageBuffer &src,
                      double brightness,
                      double exposure,
                      double contrast,
                      bool histogramEqualize,
                      const CurvesParams &curves);

} // namespace tone
} // namespace dsp

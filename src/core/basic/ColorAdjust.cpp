#include "core/basic/ColorAdjust.h"

#include "core/ColorSpace.h"

#include <algorithm>
#include <cmath>

namespace dsp {
namespace coloradjust {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kEps = 1e-9;

// HSL 八色区中心色相（度）：红 / 橙 / 黄 / 绿 / 青 / 蓝 / 紫 / 品红
constexpr double kHslCenters[8] = {0.0, 30.0, 60.0, 90.0, 150.0, 210.0, 270.0, 330.0};

double hueDistance(double a, double b) noexcept
{
    double d = std::fabs(a - b);
    if (d > 180.0) d = 360.0 - d;
    return d;
}

double clampUnit(double v) noexcept
{
    if (v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

} // namespace

bool ColorParams::isIdentity() const noexcept
{
    if (std::fabs(saturation) > kEps || std::fabs(temperature) > kEps ||
        std::fabs(tint) > kEps) {
        return false;
    }
    for (const auto &r : hsl) {
        if (std::fabs(r.hueShift) > kEps || std::fabs(r.saturation) > kEps ||
            std::fabs(r.luminance) > kEps) {
            return false;
        }
    }
    return true;
}

// 算法名称：色彩调节（饱和度 / 色温 / 色调 / HSL 八色区分色）
// 数学公式：
//   色温（暖/冷）：R *= 1 + 0.25t, B *= 1 - 0.25t（t ∈ [-1,1]）
//   色调（品红/绿）：R,B *= 1 + 0.20m, G *= 1 - 0.20m（m ∈ [-1,1]）
//   全局饱和度：HSL 空间 s *= 1 + sat/100
//   HSL 分色：按色相就近归属八色区，软权重 w（中心±30°内为 1，±60°外为 0，余弦过渡），
//             依次调整 h += Δh·w、s *= 1 + Δs/100·w、l *= 1 + Δl/100·w
// 时间复杂度：O(W * H)
ImageBuffer applyColor(const ImageBuffer &src, const ColorParams &params)
{
    if (src.empty()) return {};
    if (params.isIdentity()) return src.clone();

    const double warm = params.temperature / 100.0; // [-1, 1]
    const double tintv = params.tint / 100.0;       // [-1, 1]
    const double rGain = (1.0 + 0.25 * warm) * (1.0 + 0.20 * tintv);
    const double gGain = (1.0 - 0.20 * tintv);
    const double bGain = (1.0 - 0.25 * warm) * (1.0 + 0.20 * tintv);

    const double globalSat = 1.0 + params.saturation / 100.0;

    ImageBuffer dst(src.width(), src.height());
    for (int y = 0; y < src.height(); ++y) {
        const std::uint8_t *srcRow = src.row(y);
        std::uint8_t *dstRow = dst.row(y);
        for (int x = 0; x < src.width(); ++x) {
            const std::uint8_t *sp = srcRow + static_cast<std::size_t>(x) * 4;
            std::uint8_t *dp = dstRow + static_cast<std::size_t>(x) * 4;

            double r = clampUnit(static_cast<double>(sp[0]) / 255.0 * rGain);
            double g = clampUnit(static_cast<double>(sp[1]) / 255.0 * gGain);
            double b = clampUnit(static_cast<double>(sp[2]) / 255.0 * bGain);

            color::HSL hsl = color::rgbToHsl(r, g, b);

            // 全局饱和度
            hsl.s = clampUnit(hsl.s * globalSat);

            // HSL 八色区分色：就近取色相区间并按软权重叠加
            int best = 0;
            double bestDist = 1e18;
            for (int i = 0; i < 8; ++i) {
                const double d = hueDistance(hsl.h, kHslCenters[i]);
                if (d < bestDist) {
                    bestDist = d;
                    best = i;
                }
            }
            double w = 0.0;
            if (bestDist <= 30.0) {
                w = 1.0;
            } else if (bestDist <= 60.0) {
                w = std::cos((bestDist - 30.0) / 30.0 * (kPi / 2.0));
            }

            const HslRange &range = params.hsl[best];
            if (w > kEps) {
                hsl.h += range.hueShift * w;
                hsl.s = clampUnit(hsl.s * (1.0 + range.saturation / 100.0 * w));
                hsl.l = clampUnit(hsl.l * (1.0 + range.luminance / 100.0 * w));
            }

            color::hslToRgb(hsl, r, g, b);
            dp[0] = clamp8(r * 255.0);
            dp[1] = clamp8(g * 255.0);
            dp[2] = clamp8(b * 255.0);
            dp[3] = sp[3];
        }
    }
    return dst;
}

} // namespace coloradjust
} // namespace dsp

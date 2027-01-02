#include "core/basic/Tone.h"

#include "core/ColorSpace.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dsp {
namespace tone {

namespace {

constexpr double kEps = 1e-9;

// 排序并归一化控制点：x / y 钳位到 [0, 1]，去除重复 x（保留后者），补齐两端点
std::vector<CurvePoint> preparePoints(const std::vector<CurvePoint> &input)
{
    std::vector<CurvePoint> pts;
    pts.reserve(input.size() + 2);
    for (const auto &p : input) {
        pts.push_back(CurvePoint{std::clamp(p.x, 0.0, 1.0), std::clamp(p.y, 0.0, 1.0)});
    }
    std::sort(pts.begin(), pts.end(),
              [](const CurvePoint &a, const CurvePoint &b) { return a.x < b.x; });

    std::vector<CurvePoint> dedup;
    for (const auto &p : pts) {
        if (!dedup.empty() && std::fabs(dedup.back().x - p.x) < kEps) {
            dedup.back().y = p.y;
        } else {
            dedup.push_back(p);
        }
    }

    if (dedup.empty()) return {};
    if (dedup.front().x > kEps) {
        dedup.insert(dedup.begin(), CurvePoint{0.0, dedup.front().y});
    }
    if (dedup.back().x < 1.0 - kEps) {
        dedup.push_back(CurvePoint{1.0, dedup.back().y});
    }
    return dedup;
}

// 光影调整 LUT：亮度（加法）-> 曝光（乘法）-> 对比度（以 128 为轴的增益）
std::vector<std::uint8_t> buildToneLUT(double brightness, double exposure, double contrast)
{
    std::vector<std::uint8_t> lut(256);
    const double c = std::clamp(contrast, -100.0, 100.0);
    const double f = (259.0 * (c + 255.0)) / (255.0 * (259.0 - c));
    const double gain = std::pow(2.0, std::clamp(exposure, -100.0, 100.0) / 100.0);
    const double offset = std::clamp(brightness, -100.0, 100.0) * 2.55;

    for (int i = 0; i < 256; ++i) {
        double v = static_cast<double>(i) + offset;
        v *= gain;
        v = (v - 128.0) * f + 128.0;
        lut[static_cast<std::size_t>(i)] = clamp8(v);
    }
    return lut;
}

} // namespace

bool CurvesParams::isIdentity() const noexcept
{
    if (!enabled) return true;
    return rgb.size() < 2 && red.size() < 2 && green.size() < 2 && blue.size() < 2;
}

// 算法名称：曲线查找表构建（分段线性 / 三次样条）
// 数学公式：
//   分段线性：对相邻控制点 (x0,y0),(x1,y1)，y = y0 + (x-x0)/(x1-x0) * (y1-y0)
//   三次样条：自然边界二阶导为零，解三对角方程组得到各节点二阶导 M，
//             y = A*y0 + B*y1 + ((A^3-A)*M0 + (B^3-B)*M1) * h^2/6
// 边界处理：控制点 x 归一化到 [0,1]，自动补齐 (0,?) 与 (1,?) 端点；不足两点返回恒等映射。
std::vector<std::uint8_t> buildCurveLUT(const std::vector<CurvePoint> &input, CurveMethod method)
{
    std::vector<std::uint8_t> lut(256);
    for (int i = 0; i < 256; ++i) {
        lut[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    }

    const std::vector<CurvePoint> pts = preparePoints(input);
    const int n = static_cast<int>(pts.size());
    if (n < 2) return lut;

    if (method == CurveMethod::Linear) {
        std::size_t seg = 0;
        for (int i = 0; i < 256; ++i) {
            const double x = static_cast<double>(i) / 255.0;
            while (seg + 1 < pts.size() && x > pts[seg + 1].x) {
                ++seg;
            }
            const CurvePoint &a = pts[seg];
            const CurvePoint &b = pts[seg + 1];
            const double h = b.x - a.x;
            const double y = (h <= kEps) ? b.y : (a.y + (x - a.x) / h * (b.y - a.y));
            lut[static_cast<std::size_t>(i)] = clamp8(y * 255.0);
        }
        return lut;
    }

    // 自然三次样条：先求各节点二阶导数 M
    std::vector<double> h(static_cast<std::size_t>(n), 0.0);
    for (int i = 0; i < n - 1; ++i) {
        h[static_cast<std::size_t>(i)] =
            pts[static_cast<std::size_t>(i + 1)].x - pts[static_cast<std::size_t>(i)].x;
    }

    std::vector<double> alpha(static_cast<std::size_t>(n), 0.0);
    for (int i = 1; i < n - 1; ++i) {
        const double hi = h[static_cast<std::size_t>(i - 1)];
        const double hj = h[static_cast<std::size_t>(i)];
        if (hi <= kEps || hj <= kEps) continue;
        alpha[static_cast<std::size_t>(i)] =
            3.0 / hj * (pts[static_cast<std::size_t>(i + 1)].y - pts[static_cast<std::size_t>(i)].y) -
            3.0 / hi * (pts[static_cast<std::size_t>(i)].y - pts[static_cast<std::size_t>(i - 1)].y);
    }

    std::vector<double> l(static_cast<std::size_t>(n), 0.0);
    std::vector<double> mu(static_cast<std::size_t>(n), 0.0);
    std::vector<double> z(static_cast<std::size_t>(n), 0.0);
    std::vector<double> M(static_cast<std::size_t>(n), 0.0);
    for (int i = 1; i < n - 1; ++i) {
        const double hi = h[static_cast<std::size_t>(i - 1)];
        const double hj = h[static_cast<std::size_t>(i)];
        double li = 2.0 * (pts[static_cast<std::size_t>(i + 1)].x - pts[static_cast<std::size_t>(i - 1)].x) -
                    hi * mu[static_cast<std::size_t>(i - 1)];
        if (std::fabs(li) <= kEps) li = kEps;
        l[static_cast<std::size_t>(i)] = li;
        mu[static_cast<std::size_t>(i)] = hj / li;
        z[static_cast<std::size_t>(i)] =
            (alpha[static_cast<std::size_t>(i)] - hi * z[static_cast<std::size_t>(i - 1)]) / li;
    }
    for (int i = n - 2; i >= 1; --i) {
        M[static_cast<std::size_t>(i)] =
            z[static_cast<std::size_t>(i)] - mu[static_cast<std::size_t>(i)] * M[static_cast<std::size_t>(i + 1)];
    }

    std::size_t seg = 0;
    for (int i = 0; i < 256; ++i) {
        const double x = static_cast<double>(i) / 255.0;
        while (seg + 1 < pts.size() && x > pts[seg + 1].x) {
            ++seg;
        }
        const CurvePoint &a = pts[seg];
        const CurvePoint &b = pts[seg + 1];
        const double hi = b.x - a.x;
        double y;
        if (hi <= kEps) {
            y = b.y;
        } else {
            const double A = (b.x - x) / hi;
            const double B = (x - a.x) / hi;
            y = A * a.y + B * b.y +
                ((A * A * A - A) * M[seg] + (B * B * B - B) * M[seg + 1]) * (hi * hi) / 6.0;
        }
        lut[static_cast<std::size_t>(i)] = clamp8(y * 255.0);
    }
    return lut;
}

// 算法名称：直方图统计（Histogram）
// 数学公式：H_c(k) = #{像素 | I_c(x,y) = k}, k ∈ [0,255]；亮度 luma = 0.299R + 0.587G + 0.114B
// 时间复杂度：O(W * H)
Histogram computeHistogram(const ImageBuffer &src)
{
    Histogram hist;
    if (src.empty()) return hist;

    for (int y = 0; y < src.height(); ++y) {
        const std::uint8_t *row = src.row(y);
        for (int x = 0; x < src.width(); ++x) {
            const std::uint8_t *p = row + static_cast<std::size_t>(x) * 4;
            const std::uint8_t r = p[0];
            const std::uint8_t g = p[1];
            const std::uint8_t b = p[2];
            ++hist.r[r];
            ++hist.g[g];
            ++hist.b[b];
            const std::uint8_t luma =
                static_cast<std::uint8_t>(std::lround(0.299 * r + 0.587 * g + 0.114 * b));
            ++hist.luma[luma];
        }
    }
    return hist;
}

// 算法名称：亮度直方图均衡化（Histogram Equalization）
// 数学公式：映射 T(k) = (CDF(k) - CDF_min) / (N - CDF_min) * 255
// 实现策略：仅在 YCbCr 亮度通道上做均衡，保持 Cb/Cr 色度不变，避免偏色。
ImageBuffer equalizeHistogram(const ImageBuffer &src)
{
    if (src.empty()) return {};

    const Histogram hist = computeHistogram(src);
    const std::size_t total = src.pixelCount();
    if (total == 0) return src.clone();

    std::uint32_t cdf[256];
    cdf[0] = hist.luma[0];
    for (int i = 1; i < 256; ++i) {
        cdf[i] = cdf[i - 1] + hist.luma[i];
    }
    const double denom = static_cast<double>(total - cdf[0]);

    std::uint8_t map[256];
    for (int i = 0; i < 256; ++i) {
        map[i] = denom > 1e-12
                     ? clamp8((static_cast<double>(cdf[i]) - static_cast<double>(cdf[0])) / denom * 255.0)
                     : static_cast<std::uint8_t>(i);
    }

    ImageBuffer dst(src.width(), src.height());
    for (int y = 0; y < src.height(); ++y) {
        const std::uint8_t *srcRow = src.row(y);
        std::uint8_t *dstRow = dst.row(y);
        for (int x = 0; x < src.width(); ++x) {
            const std::uint8_t *sp = srcRow + static_cast<std::size_t>(x) * 4;
            std::uint8_t *dp = dstRow + static_cast<std::size_t>(x) * 4;

            color::YCbCr c = color::rgbToYCbCr(sp[0], sp[1], sp[2]);
            c.y = static_cast<double>(map[clamp8(c.y)]);
            color::yCbCrToRgb(c, dp[0], dp[1], dp[2]);
            dp[3] = sp[3];
        }
    }
    return dst;
}

// 光影调色管线：LUT 光影 -> 曲线 -> 直方图均衡（仅处理 RGB，保留 Alpha）
ImageBuffer applyTone(const ImageBuffer &src,
                      double brightness,
                      double exposure,
                      double contrast,
                      bool histogramEqualize,
                      const CurvesParams &curves)
{
    if (src.empty()) return {};

    const bool toneActive = std::fabs(brightness) > kEps || std::fabs(exposure) > kEps ||
                            std::fabs(contrast) > kEps;
    if (!toneActive && !histogramEqualize && curves.isIdentity()) {
        return src.clone();
    }

    const std::vector<std::uint8_t> toneLUT = buildToneLUT(brightness, exposure, contrast);

    const bool useRgb = curves.enabled && curves.rgb.size() >= 2;
    const bool useR = curves.enabled && curves.red.size() >= 2;
    const bool useG = curves.enabled && curves.green.size() >= 2;
    const bool useB = curves.enabled && curves.blue.size() >= 2;
    const std::vector<std::uint8_t> rgbLUT =
        useRgb ? buildCurveLUT(curves.rgb, curves.method) : std::vector<std::uint8_t>();
    const std::vector<std::uint8_t> rLUT =
        useR ? buildCurveLUT(curves.red, curves.method) : std::vector<std::uint8_t>();
    const std::vector<std::uint8_t> gLUT =
        useG ? buildCurveLUT(curves.green, curves.method) : std::vector<std::uint8_t>();
    const std::vector<std::uint8_t> bLUT =
        useB ? buildCurveLUT(curves.blue, curves.method) : std::vector<std::uint8_t>();

    ImageBuffer out(src.width(), src.height());
    for (int y = 0; y < src.height(); ++y) {
        const std::uint8_t *srcRow = src.row(y);
        std::uint8_t *dstRow = out.row(y);
        for (int x = 0; x < src.width(); ++x) {
            const std::uint8_t *sp = srcRow + static_cast<std::size_t>(x) * 4;
            std::uint8_t *dp = dstRow + static_cast<std::size_t>(x) * 4;

            std::uint8_t r = toneLUT[sp[0]];
            std::uint8_t g = toneLUT[sp[1]];
            std::uint8_t b = toneLUT[sp[2]];

            if (useRgb) {
                r = rgbLUT[r];
                g = rgbLUT[g];
                b = rgbLUT[b];
            }
            if (useR) r = rLUT[r];
            if (useG) g = gLUT[g];
            if (useB) b = bLUT[b];

            dp[0] = r;
            dp[1] = g;
            dp[2] = b;
            dp[3] = sp[3];
        }
    }

    if (histogramEqualize) {
        out = equalizeHistogram(out);
    }
    return out;
}

} // namespace tone
} // namespace dsp

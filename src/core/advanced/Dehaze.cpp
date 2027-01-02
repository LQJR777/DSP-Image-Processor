#include "core/advanced/Dehaze.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dsp {
namespace dehaze {

namespace {

// 可分离滑动窗口均值滤波（单通道 double，运行和 O(N)）
std::vector<double> boxMean(const std::vector<double> &src, int w, int h, int r)
{
    std::vector<double> tmp(src.size());
    std::vector<double> dst(src.size());
    const double invWindow = 1.0 / static_cast<double>(2 * r + 1);

    for (int y = 0; y < h; ++y) {
        const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        double sum = 0.0;
        for (int dx = -r; dx <= r; ++dx) {
            const int sx = std::clamp(dx, 0, w - 1);
            sum += src[row + static_cast<std::size_t>(sx)];
        }
        tmp[row] = sum * invWindow;
        for (int x = 1; x < w; ++x) {
            const int xOut = std::clamp(x - 1 - r, 0, w - 1);
            const int xIn = std::clamp(x + r, 0, w - 1);
            sum += src[row + static_cast<std::size_t>(xIn)] -
                   src[row + static_cast<std::size_t>(xOut)];
            tmp[row + static_cast<std::size_t>(x)] = sum * invWindow;
        }
    }

    for (int x = 0; x < w; ++x) {
        double sum = 0.0;
        for (int dy = -r; dy <= r; ++dy) {
            const int sy = std::clamp(dy, 0, h - 1);
            sum += tmp[static_cast<std::size_t>(sy) * static_cast<std::size_t>(w) +
                       static_cast<std::size_t>(x)];
        }
        dst[static_cast<std::size_t>(x)] = sum * invWindow;
        for (int y = 1; y < h; ++y) {
            const int yOut = std::clamp(y - 1 - r, 0, h - 1);
            const int yIn = std::clamp(y + r, 0, h - 1);
            sum += tmp[static_cast<std::size_t>(yIn) * static_cast<std::size_t>(w) +
                       static_cast<std::size_t>(x)] -
                   tmp[static_cast<std::size_t>(yOut) * static_cast<std::size_t>(w) +
                       static_cast<std::size_t>(x)];
            dst[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                static_cast<std::size_t>(x)] = sum * invWindow;
        }
    }
    return dst;
}

// 可分离滑动窗口最小值滤波（单通道 double，用于暗通道先验）
std::vector<double> boxMin(const std::vector<double> &src, int w, int h, int r)
{
    std::vector<double> tmp(src.size());
    std::vector<double> dst(src.size());

    for (int y = 0; y < h; ++y) {
        const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        for (int x = 0; x < w; ++x) {
            double m = 1e18;
            for (int dx = -r; dx <= r; ++dx) {
                const int sx = std::clamp(x + dx, 0, w - 1);
                m = std::min(m, src[row + static_cast<std::size_t>(sx)]);
            }
            tmp[row + static_cast<std::size_t>(x)] = m;
        }
    }

    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y) {
            double m = 1e18;
            for (int dy = -r; dy <= r; ++dy) {
                const int sy = std::clamp(y + dy, 0, h - 1);
                m = std::min(m, tmp[static_cast<std::size_t>(sy) * static_cast<std::size_t>(w) +
                                    static_cast<std::size_t>(x)]);
            }
            dst[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                static_cast<std::size_t>(x)] = m;
        }
    }
    return dst;
}

} // namespace

// 算法名称：暗通道先验去雾 + 导向滤波（Dark Channel Prior + Guided Filter）
// 数学公式（He et al., 2009/2013）：
//   大气散射模型：I = J * t + A * (1 - t)
//   暗通道：J_dark(x) = min_{y∈Ω(x)} min_{c∈{R,G,B}} J_c(y) ≈ 0
//   透射率：t(x) = 1 - ω * (I_dark(x) / A)，ω 为雾保留系数
//   导向滤波：q_i = a_k * I_i + b_k，a_k = cov(I,p)/(var(I)+ε)，b_k = mean(p) - a_k * mean(I)
//   恢复：J = (I - A) / max(t, t0) + A
// 时间复杂度：O(W * H * r)，空间复杂度：O(W * H)
ImageBuffer applyDehaze(const ImageBuffer &src, double strength, double omega, double t0)
{
    if (src.empty() || strength <= 1e-6) return src.clone();

    const int w = src.width();
    const int h = src.height();
    const std::size_t n = src.pixelCount();

    // 归一化到 [0,1]：r/g/b 通道、暗通道值、灰度引导图
    std::vector<double> rch(n), gch(n), bch(n), dark(n), gray(n);
    for (int y = 0; y < h; ++y) {
        const std::uint8_t *row = src.row(y);
        for (int x = 0; x < w; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                  static_cast<std::size_t>(x);
            const std::uint8_t *p = row + static_cast<std::size_t>(x) * 4;
            const double r = p[0] / 255.0;
            const double g = p[1] / 255.0;
            const double b = p[2] / 255.0;
            rch[i] = r;
            gch[i] = g;
            bch[i] = b;
            dark[i] = std::min({r, g, b});
            gray[i] = 0.299 * r + 0.587 * g + 0.114 * b;
        }
    }

    // 1. 暗通道：局部最小滤波（15x15 窗口）
    const int patchRadius = 7;
    const std::vector<double> darkChannel = boxMin(dark, w, h, patchRadius);

    // 2. 大气光 A：取暗通道最亮的 0.1% 像素，以其平均 RGB 作为大气光
    std::vector<double> sorted = darkChannel;
    std::sort(sorted.begin(), sorted.end(), [](double a, double b) { return a > b; });
    const std::size_t top = std::max<std::size_t>(1, n / 1000);
    const double threshold = sorted[std::min<std::size_t>(top, sorted.size() - 1)];

    double ar = 0.0, ag = 0.0, ab = 0.0;
    std::size_t cnt = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (darkChannel[i] >= threshold) {
            ar += rch[i];
            ag += gch[i];
            ab += bch[i];
            ++cnt;
        }
    }
    if (cnt == 0) {
        ar = ag = ab = 1.0;
    } else {
        ar /= static_cast<double>(cnt);
        ag /= static_cast<double>(cnt);
        ab /= static_cast<double>(cnt);
    }
    const double aDark = std::min({ar, ag, ab});

    // 3. 粗略透射率
    std::vector<double> trans(n);
    for (std::size_t i = 0; i < n; ++i) {
        trans[i] = 1.0 - omega * (darkChannel[i] / std::max(aDark, 1e-6));
        trans[i] = std::clamp(trans[i], 0.0, 1.0);
    }

    // 4. 导向滤波优化透射率（引导图为灰度图）
    const double eps = 1e-3;
    const int guidedRadius = 8;
    const std::vector<double> meanI = boxMean(gray, w, h, guidedRadius);
    const std::vector<double> meanP = boxMean(trans, w, h, guidedRadius);

    std::vector<double> ip(n), ii(n);
    for (std::size_t i = 0; i < n; ++i) {
        ip[i] = gray[i] * trans[i];
        ii[i] = gray[i] * gray[i];
    }
    const std::vector<double> meanIp = boxMean(ip, w, h, guidedRadius);
    const std::vector<double> meanII = boxMean(ii, w, h, guidedRadius);

    std::vector<double> a(n), b(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double varI = meanII[i] - meanI[i] * meanI[i];
        a[i] = (meanIp[i] - meanI[i] * meanP[i]) / (varI + eps);
        b[i] = meanP[i] - a[i] * meanI[i];
    }
    const std::vector<double> meanA = boxMean(a, w, h, guidedRadius);
    const std::vector<double> meanB = boxMean(b, w, h, guidedRadius);

    // 5. 恢复无雾图像并按强度混合
    const double blend = std::clamp(strength / 100.0, 0.0, 1.0);
    const double tMin = std::clamp(t0, 0.05, 0.5);
    ImageBuffer dst(w, h);
    for (int y = 0; y < h; ++y) {
        const std::uint8_t *srcRow = src.row(y);
        std::uint8_t *dstRow = dst.row(y);
        for (int x = 0; x < w; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                  static_cast<std::size_t>(x);
            const double t = std::max(meanA[i] * gray[i] + meanB[i], tMin);

            const std::uint8_t *sp = srcRow + static_cast<std::size_t>(x) * 4;
            std::uint8_t *dp = dstRow + static_cast<std::size_t>(x) * 4;

            const double jr = (rch[i] - ar) / t + ar;
            const double jg = (gch[i] - ag) / t + ag;
            const double jb = (bch[i] - ab) / t + ab;

            dp[0] = clamp8((static_cast<double>(sp[0]) / 255.0 * (1.0 - blend) + jr * blend) * 255.0);
            dp[1] = clamp8((static_cast<double>(sp[1]) / 255.0 * (1.0 - blend) + jg * blend) * 255.0);
            dp[2] = clamp8((static_cast<double>(sp[2]) / 255.0 * (1.0 - blend) + jb * blend) * 255.0);
            dp[3] = sp[3];
        }
    }
    return dst;
}

} // namespace dehaze
} // namespace dsp

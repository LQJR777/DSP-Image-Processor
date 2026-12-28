#include "core/basic/SpatialFilter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dsp {
namespace filter {

namespace {

constexpr double kEps = 1e-6;

// 将 [0, 1] 浮点像素与原图按权重 t 线性混合（保留 src Alpha）
ImageBuffer blendWithSource(const ImageBuffer &src, const ImageBuffer &filtered, double t)
{
    if (t <= kEps) return src.clone();
    if (t >= 1.0 - kEps) return filtered.clone();

    const int w = src.width();
    const int h = src.height();
    ImageBuffer dst(w, h);
    const double invT = 1.0 - t;
    const std::size_t n = src.pixelCount() * 4;
    const std::uint8_t *sp = src.data();
    const std::uint8_t *fp = filtered.data();
    std::uint8_t *dp = dst.data();

    for (std::size_t i = 0; i < n; i += 4) {
        dp[i + 0] = clamp8(invT * sp[i + 0] + t * fp[i + 0]);
        dp[i + 1] = clamp8(invT * sp[i + 1] + t * fp[i + 1]);
        dp[i + 2] = clamp8(invT * sp[i + 2] + t * fp[i + 2]);
        dp[i + 3] = sp[i + 3];
    }
    return dst;
}

// 内部浮点 RGB 可分离高斯滤波：
// 避免中间 8 位量化误差，供 gaussianBlur 与 sharpenUSM 共用。
// 时间复杂度：O(W * H * (2 * r + 1))，其中 r = max(1, ceil(3 * sigma))。
std::vector<float> gaussianBlurFloatRGB(const ImageBuffer &src, double sigma, BorderMode borderMode)
{
    const int w = src.width();
    const int h = src.height();
    const std::size_t stride = static_cast<std::size_t>(w) * 3;
    std::vector<float> out(stride * static_cast<std::size_t>(h), 0.0f);

    if (w <= 0 || h <= 0) return out;
    if (sigma <= kEps) {
        for (int y = 0; y < h; ++y) {
            const std::uint8_t *sp = src.row(y);
            float *dp = out.data() + static_cast<std::size_t>(y) * stride;
            for (int x = 0; x < w; ++x) {
                dp[x * 3 + 0] = static_cast<float>(sp[x * 4 + 0]);
                dp[x * 3 + 1] = static_cast<float>(sp[x * 4 + 1]);
                dp[x * 3 + 2] = static_cast<float>(sp[x * 4 + 2]);
            }
        }
        return out;
    }

    const std::vector<double> kernelD = buildGaussianKernel1D(sigma);
    const int kSize = static_cast<int>(kernelD.size());
    const int radius = kSize / 2;
    std::vector<float> kernel(static_cast<std::size_t>(kSize));
    for (int i = 0; i < kSize; ++i) {
        kernel[static_cast<std::size_t>(i)] = static_cast<float>(kernelD[static_cast<std::size_t>(i)]);
    }

    // 第一遍：水平一维卷积（RGB 存入浮点临时缓冲）
    std::vector<float> temp(stride * static_cast<std::size_t>(h), 0.0f);
    const int leftEnd = std::min(radius, w);
    const int interiorStart = radius;
    const int interiorEnd = w - radius;
    const int rightStart = std::max(interiorEnd, leftEnd);

    for (int y = 0; y < h; ++y) {
        const std::uint8_t *srcRow = src.row(y);
        float *tmpRow = temp.data() + static_cast<std::size_t>(y) * stride;

        // 左边界段：通过 sampleIndex 处理越界采样
        for (int x = 0; x < leftEnd; ++x) {
            float sr = 0.0f, sg = 0.0f, sb = 0.0f;
            for (int t = -radius; t <= radius; ++t) {
                const int sx = sampleIndex(x + t, w, borderMode);
                if (sx >= 0) {
                    const float wt = kernel[static_cast<std::size_t>(t + radius)];
                    const std::uint8_t *p = srcRow + static_cast<std::size_t>(sx) * 4;
                    sr += wt * static_cast<float>(p[0]);
                    sg += wt * static_cast<float>(p[1]);
                    sb += wt * static_cast<float>(p[2]);
                }
            }
            tmpRow[x * 3 + 0] = sr;
            tmpRow[x * 3 + 1] = sg;
            tmpRow[x * 3 + 2] = sb;
        }

        // 内部安全段：无边界分支的直接指针访问
        if (interiorStart < interiorEnd) {
            for (int x = interiorStart; x < interiorEnd; ++x) {
                float sr = 0.0f, sg = 0.0f, sb = 0.0f;
                const std::uint8_t *base = srcRow + static_cast<std::size_t>(x - radius) * 4;
                for (int i = 0; i < kSize; ++i) {
                    const float wt = kernel[static_cast<std::size_t>(i)];
                    const std::uint8_t *p = base + static_cast<std::size_t>(i) * 4;
                    sr += wt * static_cast<float>(p[0]);
                    sg += wt * static_cast<float>(p[1]);
                    sb += wt * static_cast<float>(p[2]);
                }
                tmpRow[x * 3 + 0] = sr;
                tmpRow[x * 3 + 1] = sg;
                tmpRow[x * 3 + 2] = sb;
            }
        }

        // 右边界段：通过 sampleIndex 处理越界采样
        for (int x = rightStart; x < w; ++x) {
            float sr = 0.0f, sg = 0.0f, sb = 0.0f;
            for (int t = -radius; t <= radius; ++t) {
                const int sx = sampleIndex(x + t, w, borderMode);
                if (sx >= 0) {
                    const float wt = kernel[static_cast<std::size_t>(t + radius)];
                    const std::uint8_t *p = srcRow + static_cast<std::size_t>(sx) * 4;
                    sr += wt * static_cast<float>(p[0]);
                    sg += wt * static_cast<float>(p[1]);
                    sb += wt * static_cast<float>(p[2]);
                }
            }
            tmpRow[x * 3 + 0] = sr;
            tmpRow[x * 3 + 1] = sg;
            tmpRow[x * 3 + 2] = sb;
        }
    }

    // 第二遍：垂直一维卷积（按行主序累加，保持良好缓存局部性）
    std::vector<float> acc(stride, 0.0f);
    for (int y = 0; y < h; ++y) {
        std::fill(acc.begin(), acc.end(), 0.0f);
        for (int t = -radius; t <= radius; ++t) {
            const int sy = sampleIndex(y + t, h, borderMode);
            if (sy < 0) continue;
            const float wt = kernel[static_cast<std::size_t>(t + radius)];
            const float *tmpRow = temp.data() + static_cast<std::size_t>(sy) * stride;
            for (std::size_t i = 0; i < stride; ++i) {
                acc[i] += wt * tmpRow[i];
            }
        }
        float *outRow = out.data() + static_cast<std::size_t>(y) * stride;
        std::copy(acc.begin(), acc.end(), outRow);
    }

    return out;
}

} // namespace

bool DetailParams::isIdentity() const noexcept
{
    const bool noSmooth = (smoothMethod == SmoothMethod::None || smoothStrength <= kEps);
    const bool noSharpen = (sharpenMethod == SharpenMethod::None || sharpenAmount <= kEps);
    return noSmooth && noSharpen;
}

// 算法名称：一维高斯卷积核构建（3σ 截断并归一化）
// 数学公式：G(k) = exp(-k^2 / (2 * σ^2)) / Σ exp(-j^2 / (2 * σ^2)),  k ∈ [-r, r]
// 截断策略：radius <= 0 时取 r = max(1, ceil(3σ))，覆盖约 99.7% 的高斯能量
// 时间复杂度：O(r)
std::vector<double> buildGaussianKernel1D(double sigma, int radius)
{
    if (sigma <= kEps) {
        return {1.0};
    }
    if (radius <= 0) {
        radius = std::max(1, static_cast<int>(std::ceil(3.0 * sigma)));
    }
    const int kSize = 2 * radius + 1;
    std::vector<double> kernel(static_cast<std::size_t>(kSize), 0.0);
    const double invTwoSigmaSq = 1.0 / (2.0 * sigma * sigma);
    double sum = 0.0;

    for (int k = -radius; k <= radius; ++k) {
        const double v = std::exp(-static_cast<double>(k * k) * invTwoSigmaSq);
        kernel[static_cast<std::size_t>(k + radius)] = v;
        sum += v;
    }

    const double invSum = 1.0 / sum;
    for (double &w : kernel) {
        w *= invSum;
    }
    return kernel;
}

// 算法名称：可分离高斯平滑滤波（Separable Gaussian Filter）
// 数学公式：G(x, y) = G_1D(x) * G_1D(y)，将二维卷积拆解为先水平后垂直两次一维卷积，
//           I_out(x, y) = Σ_t G_1D(t) [ Σ_s G_1D(s) I(x+s, y+t) ]
// 边界策略：通过 sampleIndex 支持 Clamp（边缘延伸）、Mirror（镜像）、Zero（补零）
// 时间复杂度：O(W * H * (2r + 1))，相较直接二维卷积 O(W * H * (2r + 1)^2) 显著加速
ImageBuffer gaussianBlur(const ImageBuffer &src, double sigma, BorderMode borderMode)
{
    if (src.empty()) return {};
    if (sigma <= kEps) return src.clone();

    const int w = src.width();
    const int h = src.height();
    const std::vector<float> blurred = gaussianBlurFloatRGB(src, sigma, borderMode);
    ImageBuffer dst(w, h);
    const std::size_t stride = static_cast<std::size_t>(w) * 3;

    for (int y = 0; y < h; ++y) {
        const std::uint8_t *srcRow = src.row(y);
        std::uint8_t *dstRow = dst.row(y);
        const float *bRow = blurred.data() + static_cast<std::size_t>(y) * stride;
        for (int x = 0; x < w; ++x) {
            dstRow[x * 4 + 0] = clamp8(bRow[x * 3 + 0]);
            dstRow[x * 4 + 1] = clamp8(bRow[x * 3 + 1]);
            dstRow[x * 4 + 2] = clamp8(bRow[x * 3 + 2]);
            dstRow[x * 4 + 3] = srcRow[x * 4 + 3];
        }
    }
    return dst;
}

// 算法名称：可分离滑动窗口均值滤波（Sliding-Window Box Filter）
// 数学公式：I_out(x, y) = (1 / (2r+1)^2) * Σ_{t=-r}^{r} Σ_{s=-r}^{r} I(x+s, y+t)
// 实现要点：行列两遍均维护整数滑动和（水平 int、垂直 int64_t），每次移动仅做一次减旧加新，
//           消除浮点累加漂移并与直接二维均值卷积达到逐比特精确一致。
// 边界策略：通过 sampleIndex 支持 Clamp / Mirror / Zero
// 时间复杂度：O(W * H)，严格与滤波半径 r 无关
ImageBuffer boxBlur(const ImageBuffer &src, int radius, BorderMode borderMode)
{
    if (src.empty()) return {};
    if (radius <= 0) return src.clone();

    const int w = src.width();
    const int h = src.height();
    const int k = 2 * radius + 1;
    const double invArea = 1.0 / (static_cast<double>(k) * static_cast<double>(k));
    const std::size_t stride = static_cast<std::size_t>(w) * 3;

    // 第一遍：水平一维整数滑动窗口累加（不除以 k，避免中间舍入误差）
    std::vector<int> hSum(stride * static_cast<std::size_t>(h), 0);
    const int fastStart = std::max(1, radius + 1);
    const int fastEnd = w - radius;
    const int leftBorderEnd = std::min(fastStart, w);
    const int rightBorderStart = std::max(fastEnd, leftBorderEnd);

    for (int y = 0; y < h; ++y) {
        const std::uint8_t *srcRow = src.row(y);
        int *rowSum = hSum.data() + static_cast<std::size_t>(y) * stride;

        // 初始化 x = 0 的窗口和
        int s0 = 0, s1 = 0, s2 = 0;
        for (int dx = -radius; dx <= radius; ++dx) {
            const int sx = sampleIndex(dx, w, borderMode);
            if (sx >= 0) {
                const std::uint8_t *p = srcRow + static_cast<std::size_t>(sx) * 4;
                s0 += p[0];
                s1 += p[1];
                s2 += p[2];
            }
        }
        rowSum[0] = s0;
        rowSum[1] = s1;
        rowSum[2] = s2;

        // 左侧边界滑窗
        for (int x = 1; x < leftBorderEnd; ++x) {
            const int sxOut = sampleIndex(x - 1 - radius, w, borderMode);
            const int sxIn = sampleIndex(x + radius, w, borderMode);
            if (sxOut >= 0) {
                const std::uint8_t *p = srcRow + static_cast<std::size_t>(sxOut) * 4;
                s0 -= p[0];
                s1 -= p[1];
                s2 -= p[2];
            }
            if (sxIn >= 0) {
                const std::uint8_t *p = srcRow + static_cast<std::size_t>(sxIn) * 4;
                s0 += p[0];
                s1 += p[1];
                s2 += p[2];
            }
            rowSum[x * 3 + 0] = s0;
            rowSum[x * 3 + 1] = s1;
            rowSum[x * 3 + 2] = s2;
        }

        // 内部无分支滑窗快路径
        if (fastStart < fastEnd) {
            for (int x = fastStart; x < fastEnd; ++x) {
                const std::uint8_t *pOut = srcRow + static_cast<std::size_t>(x - 1 - radius) * 4;
                const std::uint8_t *pIn = srcRow + static_cast<std::size_t>(x + radius) * 4;
                s0 += static_cast<int>(pIn[0]) - static_cast<int>(pOut[0]);
                s1 += static_cast<int>(pIn[1]) - static_cast<int>(pOut[1]);
                s2 += static_cast<int>(pIn[2]) - static_cast<int>(pOut[2]);
                rowSum[x * 3 + 0] = s0;
                rowSum[x * 3 + 1] = s1;
                rowSum[x * 3 + 2] = s2;
            }
        }

        // 右侧边界滑窗
        for (int x = rightBorderStart; x < w; ++x) {
            const int sxOut = sampleIndex(x - 1 - radius, w, borderMode);
            const int sxIn = sampleIndex(x + radius, w, borderMode);
            if (sxOut >= 0) {
                const std::uint8_t *p = srcRow + static_cast<std::size_t>(sxOut) * 4;
                s0 -= p[0];
                s1 -= p[1];
                s2 -= p[2];
            }
            if (sxIn >= 0) {
                const std::uint8_t *p = srcRow + static_cast<std::size_t>(sxIn) * 4;
                s0 += p[0];
                s1 += p[1];
                s2 += p[2];
            }
            rowSum[x * 3 + 0] = s0;
            rowSum[x * 3 + 1] = s1;
            rowSum[x * 3 + 2] = s2;
        }
    }

    // 第二遍：垂直一维列滑动和（按行主序扫掠，保持缓存友好）
    ImageBuffer dst(w, h);
    std::vector<std::int64_t> colSum(stride, 0);
    for (int dy = -radius; dy <= radius; ++dy) {
        const int sy = sampleIndex(dy, h, borderMode);
        if (sy < 0) continue;
        const int *rowSum = hSum.data() + static_cast<std::size_t>(sy) * stride;
        for (std::size_t i = 0; i < stride; ++i) {
            colSum[i] += rowSum[i];
        }
    }

    for (int y = 0; y < h; ++y) {
        const std::uint8_t *srcRow = src.row(y);
        std::uint8_t *dstRow = dst.row(y);
        for (int x = 0; x < w; ++x) {
            dstRow[x * 4 + 0] = clamp8(static_cast<double>(colSum[x * 3 + 0]) * invArea);
            dstRow[x * 4 + 1] = clamp8(static_cast<double>(colSum[x * 3 + 1]) * invArea);
            dstRow[x * 4 + 2] = clamp8(static_cast<double>(colSum[x * 3 + 2]) * invArea);
            dstRow[x * 4 + 3] = srcRow[x * 4 + 3];
        }

        if (y + 1 < h) {
            const int yOut = sampleIndex(y - radius, h, borderMode);
            const int yIn = sampleIndex(y + 1 + radius, h, borderMode);
            if (yOut >= 0 && yIn >= 0) {
                const int *outRow = hSum.data() + static_cast<std::size_t>(yOut) * stride;
                const int *inRow = hSum.data() + static_cast<std::size_t>(yIn) * stride;
                for (std::size_t i = 0; i < stride; ++i) {
                    colSum[i] += static_cast<std::int64_t>(inRow[i]) - static_cast<std::int64_t>(outRow[i]);
                }
            } else if (yIn >= 0) {
                const int *inRow = hSum.data() + static_cast<std::size_t>(yIn) * stride;
                for (std::size_t i = 0; i < stride; ++i) {
                    colSum[i] += static_cast<std::int64_t>(inRow[i]);
                }
            } else if (yOut >= 0) {
                const int *outRow = hSum.data() + static_cast<std::size_t>(yOut) * stride;
                for (std::size_t i = 0; i < stride; ++i) {
                    colSum[i] -= static_cast<std::int64_t>(outRow[i]);
                }
            }
        }
    }

    return dst;
}

// 算法名称：拉普拉斯二阶微分锐化（Laplacian Sharpening）
// 数学公式：4-邻域：∇²I = I(x,y-1) + I(x,y+1) + I(x-1,y) + I(x+1,y) - 4*I(x,y)
//           8-邻域：∇²I = Σ(8个周围邻域像素) - 8*I(x,y)（对角方向亦各向同性）
//           输出：I_out = clamp(I - α * ∇²I, 0, 255)
// 边界策略：内部像素使用直接指针快路径，四条边缘通过 sampleIndex 支持 Clamp / Mirror / Zero
// 时间复杂度：O(W * H)
ImageBuffer sharpenLaplacian(const ImageBuffer &src, double strength,
                             bool use8Neighbor, BorderMode borderMode)
{
    if (src.empty()) return {};
    if (strength <= kEps) return src.clone();

    const int w = src.width();
    const int h = src.height();
    ImageBuffer dst(w, h);

    auto processBorderPixel = [&](int x, int y) {
        const std::uint8_t *center = src.pixel(x, y);
        std::uint8_t *out = dst.pixel(x, y);
        for (int c = 0; c < 3; ++c) {
            const int cv = static_cast<int>(center[c]);
            int neighborSum = 0;
            neighborSum += static_cast<int>(src.at(x, y - 1, c, borderMode));
            neighborSum += static_cast<int>(src.at(x, y + 1, c, borderMode));
            neighborSum += static_cast<int>(src.at(x - 1, y, c, borderMode));
            neighborSum += static_cast<int>(src.at(x + 1, y, c, borderMode));
            int lap = 0;
            if (use8Neighbor) {
                neighborSum += static_cast<int>(src.at(x - 1, y - 1, c, borderMode));
                neighborSum += static_cast<int>(src.at(x + 1, y - 1, c, borderMode));
                neighborSum += static_cast<int>(src.at(x - 1, y + 1, c, borderMode));
                neighborSum += static_cast<int>(src.at(x + 1, y + 1, c, borderMode));
                lap = neighborSum - 8 * cv;
            } else {
                lap = neighborSum - 4 * cv;
            }
            out[c] = clamp8(static_cast<double>(cv) - strength * static_cast<double>(lap));
        }
        out[3] = center[3];
    };

    for (int y = 0; y < h; ++y) {
        if (y == 0 || y == h - 1 || w < 3) {
            for (int x = 0; x < w; ++x) {
                processBorderPixel(x, y);
            }
            continue;
        }

        // 左边缘像素
        processBorderPixel(0, y);

        // 内部无分支快路径：1 <= x < w - 1, 1 <= y < h - 1
        const std::uint8_t *rowUp = src.row(y - 1);
        const std::uint8_t *rowMid = src.row(y);
        const std::uint8_t *rowDn = src.row(y + 1);
        std::uint8_t *dstRow = dst.row(y);

        if (use8Neighbor) {
            for (int x = 1; x < w - 1; ++x) {
                const int idx = x * 4;
                const int idxL = idx - 4;
                const int idxR = idx + 4;
                for (int c = 0; c < 3; ++c) {
                    const int cv = static_cast<int>(rowMid[idx + c]);
                    const int sum = static_cast<int>(rowUp[idxL + c]) +
                                    static_cast<int>(rowUp[idx + c]) +
                                    static_cast<int>(rowUp[idxR + c]) +
                                    static_cast<int>(rowMid[idxL + c]) +
                                    static_cast<int>(rowMid[idxR + c]) +
                                    static_cast<int>(rowDn[idxL + c]) +
                                    static_cast<int>(rowDn[idx + c]) +
                                    static_cast<int>(rowDn[idxR + c]);
                    const int lap = sum - 8 * cv;
                    dstRow[idx + c] = clamp8(static_cast<double>(cv) - strength * static_cast<double>(lap));
                }
                dstRow[idx + 3] = rowMid[idx + 3];
            }
        } else {
            for (int x = 1; x < w - 1; ++x) {
                const int idx = x * 4;
                const int idxL = idx - 4;
                const int idxR = idx + 4;
                for (int c = 0; c < 3; ++c) {
                    const int cv = static_cast<int>(rowMid[idx + c]);
                    const int sum = static_cast<int>(rowUp[idx + c]) +
                                    static_cast<int>(rowDn[idx + c]) +
                                    static_cast<int>(rowMid[idxL + c]) +
                                    static_cast<int>(rowMid[idxR + c]);
                    const int lap = sum - 4 * cv;
                    dstRow[idx + c] = clamp8(static_cast<double>(cv) - strength * static_cast<double>(lap));
                }
                dstRow[idx + 3] = rowMid[idx + 3];
            }
        }

        // 右边缘像素
        processBorderPixel(w - 1, y);
    }

    return dst;
}

// 算法名称：非锐化掩模锐化（Unsharp Masking, USM）
// 数学公式：I_blur = G_σ * I（浮点精度低通分量）
//           diff   = I - I_blur（高频细节残差）
//           I_out  = |diff| >= T ? clamp(I + amount * diff, 0, 255) : I
// 边界策略：低通分量沿用可分离高斯滤波的 sampleIndex 策略
// 时间复杂度：O(W * H * (2r + 1))，其中 r = max(1, ceil(3σ))
ImageBuffer sharpenUSM(const ImageBuffer &src, double amount, double sigma,
                       int threshold, BorderMode borderMode)
{
    if (src.empty()) return {};
    if (amount <= kEps || sigma <= kEps) return src.clone();

    const int w = src.width();
    const int h = src.height();
    const std::vector<float> blurred = gaussianBlurFloatRGB(src, sigma, borderMode);
    const double thr = static_cast<double>(std::max(0, threshold));
    const std::size_t stride = static_cast<std::size_t>(w) * 3;
    ImageBuffer dst(w, h);

    for (int y = 0; y < h; ++y) {
        const std::uint8_t *srcRow = src.row(y);
        std::uint8_t *dstRow = dst.row(y);
        const float *bRow = blurred.data() + static_cast<std::size_t>(y) * stride;
        for (int x = 0; x < w; ++x) {
            for (int c = 0; c < 3; ++c) {
                const double orig = static_cast<double>(srcRow[x * 4 + c]);
                const double diff = orig - static_cast<double>(bRow[x * 3 + c]);
                if (std::fabs(diff) >= thr) {
                    dstRow[x * 4 + c] = clamp8(orig + amount * diff);
                } else {
                    dstRow[x * 4 + c] = srcRow[x * 4 + c];
                }
            }
            dstRow[x * 4 + 3] = srcRow[x * 4 + 3];
        }
    }
    return dst;
}

// 空间域细节处理管线：先平滑降噪，再锐化增强（防止锐化放大原始高频噪点）
ImageBuffer applyDetail(const ImageBuffer &src, const DetailParams &params)
{
    if (src.empty()) return {};
    if (params.isIdentity()) return src.clone();

    ImageBuffer cur = src;

    // 1. 平滑滤波
    if (params.smoothMethod != SmoothMethod::None && params.smoothStrength > kEps) {
        ImageBuffer smoothed;
        if (params.smoothMethod == SmoothMethod::Gaussian) {
            const double sigma = std::clamp(params.gaussianSigma, 0.1, 10.0);
            smoothed = gaussianBlur(cur, sigma, params.borderMode);
        } else if (params.smoothMethod == SmoothMethod::Box) {
            const int radius = std::clamp(params.boxRadius, 1, 20);
            smoothed = boxBlur(cur, radius, params.borderMode);
        }
        if (!smoothed.empty()) {
            const double t = std::clamp(params.smoothStrength / 100.0, 0.0, 1.0);
            if (t < 1.0 - kEps) {
                cur = blendWithSource(cur, smoothed, t);
            } else {
                cur = std::move(smoothed);
            }
        }
    }

    // 2. 锐化增强
    if (params.sharpenMethod != SharpenMethod::None && params.sharpenAmount > kEps) {
        const double s = std::clamp(params.sharpenAmount, 0.0, 100.0) / 100.0;
        switch (params.sharpenMethod) {
        case SharpenMethod::USM: {
            const double radius = std::clamp(params.usmRadius, 0.3, 8.0);
            const int threshold = std::clamp(params.usmThreshold, 0, 64);
            cur = sharpenUSM(cur, s * 2.5, radius, threshold, params.borderMode);
            break;
        }
        case SharpenMethod::Laplacian4:
            cur = sharpenLaplacian(cur, s * 1.2, false, params.borderMode);
            break;
        case SharpenMethod::Laplacian8:
            cur = sharpenLaplacian(cur, s * 0.6, true, params.borderMode);
            break;
        case SharpenMethod::None:
        default:
            break;
        }
    }

    return cur;
}

} // namespace filter
} // namespace dsp

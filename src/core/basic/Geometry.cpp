#include "core/basic/Geometry.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dsp {
namespace geometry {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kAngleEpsilon = 1e-6;
constexpr double kRectEpsilon = 1e-6;

double clamp01(double v) noexcept
{
    if (v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

int normalizeQuarterTurns(int quarterTurns) noexcept
{
    return ((quarterTurns % 4) + 4) % 4;
}

double normalizeAngle360(double angleDegrees) noexcept
{
    double a = std::fmod(angleDegrees, 360.0);
    if (a < 0.0) a += 360.0;
    return a;
}

// 判断给定角度是否非常接近 90° 整数倍；若是则输出对应的旋转次数并返回 true
bool tryMatchQuarterTurn(double angleDegrees, int &quarterTurns) noexcept
{
    const double norm = normalizeAngle360(angleDegrees);
    const double rounded = std::round(norm / 90.0) * 90.0;
    if (std::fabs(norm - rounded) <= kAngleEpsilon) {
        quarterTurns = normalizeQuarterTurns(static_cast<int>(std::llround(rounded / 90.0)));
        return true;
    }
    return false;
}

// 计算旋转后外接画布尺寸
void computeRotatedCanvasSize(int srcW, int srcH, double angleRad,
                              bool expandCanvas, int &outW, int &outH) noexcept
{
    if (!expandCanvas) {
        outW = srcW;
        outH = srcH;
        return;
    }
    const double absCos = std::fabs(std::cos(angleRad));
    const double absSin = std::fabs(std::sin(angleRad));
    outW = std::max(1, static_cast<int>(std::ceil(srcW * absCos + srcH * absSin - 1e-9)));
    outH = std::max(1, static_cast<int>(std::ceil(srcW * absSin + srcH * absCos - 1e-9)));
}

} // namespace

bool NormalizedRect::isFull() const noexcept
{
    return x <= kRectEpsilon && y <= kRectEpsilon &&
           width >= 1.0 - kRectEpsilon && height >= 1.0 - kRectEpsilon;
}

bool GeometryParams::isIdentity() const noexcept
{
    const bool noQuarter = normalizeQuarterTurns(quarterTurns) == 0;
    const bool noFlip = !flipHorizontal && !flipVertical;
    const bool noFreeAngle = std::fabs(std::fmod(freeAngle, 360.0)) <= kAngleEpsilon;
    const bool noCrop = !cropEnabled || crop.isFull();
    return noQuarter && noFlip && noFreeAngle && noCrop;
}

CropRect toPixelRect(const NormalizedRect &norm, int imageWidth, int imageHeight) noexcept
{
    if (imageWidth <= 0 || imageHeight <= 0) return {};

    const double nx0 = clamp01(norm.x);
    const double ny0 = clamp01(norm.y);
    const double nx1 = clamp01(norm.x + std::max(0.0, norm.width));
    const double ny1 = clamp01(norm.y + std::max(0.0, norm.height));

    int x0 = static_cast<int>(std::floor(nx0 * imageWidth + 0.5));
    int y0 = static_cast<int>(std::floor(ny0 * imageHeight + 0.5));
    int x1 = static_cast<int>(std::floor(nx1 * imageWidth + 0.5));
    int y1 = static_cast<int>(std::floor(ny1 * imageHeight + 0.5));

    x0 = std::clamp(x0, 0, imageWidth - 1);
    y0 = std::clamp(y0, 0, imageHeight - 1);
    x1 = std::clamp(x1, x0 + 1, imageWidth);
    y1 = std::clamp(y1, y0 + 1, imageHeight);

    return CropRect{x0, y0, x1 - x0, y1 - y0};
}

CropRect fitAspectRatio(int imageWidth, int imageHeight, double aspectRatio) noexcept
{
    if (imageWidth <= 0 || imageHeight <= 0) return {};
    if (aspectRatio <= 0.0) return CropRect{0, 0, imageWidth, imageHeight};

    const double srcAspect = static_cast<double>(imageWidth) / static_cast<double>(imageHeight);
    int targetW = imageWidth;
    int targetH = imageHeight;

    if (srcAspect > aspectRatio) {
        // 原图偏宽：以高度为基准约束宽度
        targetW = std::max(1, static_cast<int>(std::round(imageHeight * aspectRatio)));
        targetW = std::min(targetW, imageWidth);
    } else {
        // 原图偏高：以宽度为基准约束高度
        targetH = std::max(1, static_cast<int>(std::round(imageWidth / aspectRatio)));
        targetH = std::min(targetH, imageHeight);
    }

    const int x = (imageWidth - targetW) / 2;
    const int y = (imageHeight - targetH) / 2;
    return CropRect{x, y, targetW, targetH};
}

// ============================================================================
// 算法名称：旋转后最大同比例无黑边内接矩形计算
// 数学公式：
//   原图尺寸 (W, H) 旋转角度 θ 后，设居中同比例内接矩形尺寸为 (kW, kH)。
//   该矩形四个角点逆旋转 -θ 后仍须落在 [-W/2, W/2] × [-H/2, H/2] 内，即：
//     k * (W |cosθ| + H |sinθ|) <= W  且  k * (W |sinθ| + H |cosθ|) <= H
//   由此得到最大缩放系数：
//     k = min( W / (W|cosθ| + H|sinθ|), H / (W|sinθ| + H|cosθ|) )
// 边界处理：使用 std::floor 向下取整避免 1 像素角点越界出现黑边，并钳位到合法范围。
// 时间复杂度：O(1)
// ============================================================================
CropRect maxInscribedRectAfterRotation(int srcWidth, int srcHeight,
                                       int rotatedWidth, int rotatedHeight,
                                       double angleDegrees) noexcept
{
    if (srcWidth <= 0 || srcHeight <= 0 || rotatedWidth <= 0 || rotatedHeight <= 0) return {};

    int exactTurns = 0;
    if (tryMatchQuarterTurn(angleDegrees, exactTurns)) {
        const int expectedW = (exactTurns == 1 || exactTurns == 3) ? srcHeight : srcWidth;
        const int expectedH = (exactTurns == 1 || exactTurns == 3) ? srcWidth : srcHeight;
        if (rotatedWidth == expectedW && rotatedHeight == expectedH) {
            return CropRect{0, 0, rotatedWidth, rotatedHeight};
        }
    }

    const double rad = angleDegrees * kPi / 180.0;
    const double absCos = std::fabs(std::cos(rad));
    const double absSin = std::fabs(std::sin(rad));

    const double denomW = srcWidth * absCos + srcHeight * absSin;
    const double denomH = srcWidth * absSin + srcHeight * absCos;
    if (denomW <= 1e-12 || denomH <= 1e-12) return CropRect{0, 0, rotatedWidth, rotatedHeight};

    const double scale = std::min(static_cast<double>(srcWidth) / denomW,
                                  static_cast<double>(srcHeight) / denomH);

    const int cropW = std::clamp(static_cast<int>(std::floor(srcWidth * scale)), 1, rotatedWidth);
    const int cropH = std::clamp(static_cast<int>(std::floor(srcHeight * scale)), 1, rotatedHeight);
    const int x = (rotatedWidth - cropW) / 2;
    const int y = (rotatedHeight - cropH) / 2;
    return CropRect{x, y, cropW, cropH};
}

// ============================================================================
// 算法名称：矩形 ROI 像素裁剪（Region of Interest Crop）
// 数学公式：
//   dst(x', y') = src(x0 + x', y0 + y'), 0 <= x' < W_roi, 0 <= y' < H_roi
// 边界处理：将输入矩形与原图区域 [0, W) × [0, H) 求交截断，越界不访问非法内存。
// 性能策略：利用 RGBA 行优先连续内存特性，按行调用 std::memcpy 批量拷贝。
// 时间复杂度：O(W_roi * H_roi)，空间复杂度：O(W_roi * H_roi)
// ============================================================================
ImageBuffer crop(const ImageBuffer &src, const CropRect &rect)
{
    if (src.empty() || rect.width <= 0 || rect.height <= 0) return {};

    const int x0 = std::clamp(rect.x, 0, src.width());
    const int y0 = std::clamp(rect.y, 0, src.height());
    const int x1 = std::clamp(rect.x + rect.width, 0, src.width());
    const int y1 = std::clamp(rect.y + rect.height, 0, src.height());

    const int outW = x1 - x0;
    const int outH = y1 - y0;
    if (outW <= 0 || outH <= 0) return {};

    ImageBuffer dst(outW, outH);
    const std::size_t rowBytes = static_cast<std::size_t>(outW) * 4;
    for (int y = 0; y < outH; ++y) {
        std::memcpy(dst.row(y), src.pixel(x0, y0 + y), rowBytes);
    }
    return dst;
}

ImageBuffer cropNormalized(const ImageBuffer &src, const NormalizedRect &norm)
{
    if (src.empty()) return {};
    if (norm.isFull()) return src.clone();
    const CropRect rect = toPixelRect(norm, src.width(), src.height());
    return crop(src, rect);
}

// ============================================================================
// 算法名称：水平镜像翻转（Horizontal Flip）
// 数学公式：dst(x, y) = src(W - 1 - x, y)
// 边界处理：严格在 [0, W) × [0, H) 内进行一一映射，无越界。
// 时间复杂度：O(W * H)，空间复杂度：O(W * H)
// ============================================================================
ImageBuffer flipHorizontal(const ImageBuffer &src)
{
    if (src.empty()) return {};

    const int w = src.width();
    const int h = src.height();
    ImageBuffer dst(w, h);
    for (int y = 0; y < h; ++y) {
        const std::uint8_t *srcRow = src.row(y);
        std::uint8_t *dstRow = dst.row(y);
        for (int x = 0; x < w; ++x) {
            const std::uint8_t *sp = srcRow + static_cast<std::size_t>(w - 1 - x) * 4;
            std::uint8_t *dp = dstRow + static_cast<std::size_t>(x) * 4;
            dp[0] = sp[0];
            dp[1] = sp[1];
            dp[2] = sp[2];
            dp[3] = sp[3];
        }
    }
    return dst;
}

// ============================================================================
// 算法名称：垂直镜像翻转（Vertical Flip）
// 数学公式：dst(x, y) = src(x, H - 1 - y)
// 边界处理：按整行倒序 std::memcpy，高效无越界。
// 时间复杂度：O(W * H)，空间复杂度：O(W * H)
// ============================================================================
ImageBuffer flipVertical(const ImageBuffer &src)
{
    if (src.empty()) return {};

    const int w = src.width();
    const int h = src.height();
    ImageBuffer dst(w, h);
    const std::size_t rowBytes = static_cast<std::size_t>(w) * 4;
    for (int y = 0; y < h; ++y) {
        std::memcpy(dst.row(y), src.row(h - 1 - y), rowBytes);
    }
    return dst;
}

// ============================================================================
// 算法名称：90° 整数倍无损离散旋转（Lossless 90° Rotation）
// 数学公式（屏幕坐标系 x 向右、y 向下，顺时针为正）：
//   k = ((quarterTurns % 4) + 4) % 4
//   - k = 0 (  0°)：输出 (W, H)，dst(x', y') = src(x', y')
//   - k = 1 ( 90°)：输出 (H, W)，dst(x', y') = src(y', H - 1 - x')
//   - k = 2 (180°)：输出 (W, H)，dst(x', y') = src(W - 1 - x', H - 1 - y')
//   - k = 3 (270°)：输出 (H, W)，dst(x', y') = src(W - 1 - y', x')
// 边界处理：离散坐标严格一一双射，无插值、无精度损失、无空洞。
// 时间复杂度：O(W * H)，空间复杂度：O(W * H)
// ============================================================================
ImageBuffer rotate90(const ImageBuffer &src, int quarterTurns)
{
    if (src.empty()) return {};

    const int turns = normalizeQuarterTurns(quarterTurns);
    if (turns == 0) return src.clone();

    const int w = src.width();
    const int h = src.height();

    if (turns == 2) {
        ImageBuffer dst(w, h);
        for (int y = 0; y < h; ++y) {
            const std::uint8_t *srcRow = src.row(h - 1 - y);
            std::uint8_t *dstRow = dst.row(y);
            for (int x = 0; x < w; ++x) {
                const std::uint8_t *sp = srcRow + static_cast<std::size_t>(w - 1 - x) * 4;
                std::uint8_t *dp = dstRow + static_cast<std::size_t>(x) * 4;
                dp[0] = sp[0];
                dp[1] = sp[1];
                dp[2] = sp[2];
                dp[3] = sp[3];
            }
        }
        return dst;
    }

    // 90° 或 270°：宽高互换
    ImageBuffer dst(h, w);
    if (turns == 1) {
        // 顺时针 90°：dst(x', y') = src(y', H - 1 - x')
        for (int dy = 0; dy < w; ++dy) {
            std::uint8_t *dstRow = dst.row(dy);
            for (int dx = 0; dx < h; ++dx) {
                const std::uint8_t *sp = src.pixel(dy, h - 1 - dx);
                std::uint8_t *dp = dstRow + static_cast<std::size_t>(dx) * 4;
                dp[0] = sp[0];
                dp[1] = sp[1];
                dp[2] = sp[2];
                dp[3] = sp[3];
            }
        }
    } else {
        // 顺时针 270°（逆时针 90°）：dst(x', y') = src(W - 1 - y', x')
        for (int dy = 0; dy < w; ++dy) {
            std::uint8_t *dstRow = dst.row(dy);
            const int sx = w - 1 - dy;
            for (int dx = 0; dx < h; ++dx) {
                const std::uint8_t *sp = src.pixel(sx, dx);
                std::uint8_t *dp = dstRow + static_cast<std::size_t>(dx) * 4;
                dp[0] = sp[0];
                dp[1] = sp[1];
                dp[2] = sp[2];
                dp[3] = sp[3];
            }
        }
    }
    return dst;
}

// ============================================================================
// 算法名称：双线性插值采样（Bilinear Interpolation）
// 数学公式：
//   对于浮点采样坐标 (sx, sy)：
//     x0 = floor(sx), y0 = floor(sy), x1 = x0 + 1, y1 = y0 + 1
//     u = sx - x0 ∈ [0, 1), v = sy - y0 ∈ [0, 1)
//     w00 = (1 - u)(1 - v), w10 = u(1 - v), w01 = (1 - u)v, w11 = u * v
//     I(sx, sy) = w00 * I(x0, y0) + w10 * I(x1, y0)
//               + w01 * I(x0, y1) + w11 * I(x1, y1)
// 边界处理：
//   - Zero 模式：若 (sx, sy) 完全落在 [-1, W] × [-1, H] 外直接返回全 0（透明黑）；
//     在 1 像素过渡边缘处，越界邻域点按 0 参与加权，自然实现边缘抗锯齿。
//   - Clamp / Mirror 模式：通过 sampleIndex 将越界下标映射到合法像素。
// 时间复杂度：O(1)（每像素固定 4 邻域 × 4 通道）
// ============================================================================
void sampleBilinear(const ImageBuffer &src, double sx, double sy,
                    BorderMode borderMode, std::uint8_t outRgba[4]) noexcept
{
    const int w = src.width();
    const int h = src.height();
    if (w <= 0 || h <= 0) {
        outRgba[0] = outRgba[1] = outRgba[2] = outRgba[3] = 0;
        return;
    }

    if (borderMode == BorderMode::Zero &&
        (sx <= -1.0 || sy <= -1.0 || sx >= static_cast<double>(w) || sy >= static_cast<double>(h))) {
        outRgba[0] = outRgba[1] = outRgba[2] = outRgba[3] = 0;
        return;
    }

    const int x0 = static_cast<int>(std::floor(sx));
    const int y0 = static_cast<int>(std::floor(sy));
    const int x1 = x0 + 1;
    const int y1 = y0 + 1;

    const double u = sx - static_cast<double>(x0);
    const double v = sy - static_cast<double>(y0);
    const double w00 = (1.0 - u) * (1.0 - v);
    const double w10 = u * (1.0 - v);
    const double w01 = (1.0 - u) * v;
    const double w11 = u * v;

    // 快速路径：4 个邻域采样点全部位于图像内部，跳过边界判断
    if (x0 >= 0 && y0 >= 0 && x1 < w && y1 < h) {
        const std::uint8_t *p00 = src.pixel(x0, y0);
        const std::uint8_t *p10 = src.pixel(x1, y0);
        const std::uint8_t *p01 = src.pixel(x0, y1);
        const std::uint8_t *p11 = src.pixel(x1, y1);
        for (int c = 0; c < 4; ++c) {
            const double val = w00 * p00[c] + w10 * p10[c] + w01 * p01[c] + w11 * p11[c];
            outRgba[c] = clamp8(val);
        }
        return;
    }

    // 边界路径：按指定 BorderMode 映射四个邻域下标
    const int sx0 = sampleIndex(x0, w, borderMode);
    const int sx1 = sampleIndex(x1, w, borderMode);
    const int sy0 = sampleIndex(y0, h, borderMode);
    const int sy1 = sampleIndex(y1, h, borderMode);

    static constexpr std::uint8_t kZeroPixel[4] = {0, 0, 0, 0};
    const std::uint8_t *p00 = (sx0 >= 0 && sy0 >= 0) ? src.pixel(sx0, sy0) : kZeroPixel;
    const std::uint8_t *p10 = (sx1 >= 0 && sy0 >= 0) ? src.pixel(sx1, sy0) : kZeroPixel;
    const std::uint8_t *p01 = (sx0 >= 0 && sy1 >= 0) ? src.pixel(sx0, sy1) : kZeroPixel;
    const std::uint8_t *p11 = (sx1 >= 0 && sy1 >= 0) ? src.pixel(sx1, sy1) : kZeroPixel;

    for (int c = 0; c < 4; ++c) {
        const double val = w00 * p00[c] + w10 * p10[c] + w01 * p01[c] + w11 * p11[c];
        outRgba[c] = clamp8(val);
    }
}

// ============================================================================
// 算法名称：任意角度旋转（反向映射 Inverse Mapping + 双线性插值 Bilinear Interpolation）
// 数学公式：
//   屏幕坐标系（x 向右、y 向下）下顺时针旋转 θ 弧度：
//   1. 源图几何中心 (cx_s, cy_s) = ((W - 1) / 2, (H - 1) / 2)
//   2. 若 expandCanvas = true，输出外接画布尺寸为：
//        W_out = ceil(W |cosθ| + H |sinθ|)
//        H_out = ceil(W |sinθ| + H |cosθ|)
//      目标图几何中心 (cx_d, cy_d) = ((W_out - 1) / 2, (H_out - 1) / 2)
//   3. 对每个目标像素 (x', y')，通过逆旋转矩阵反求源图浮点坐标 (sx, sy)：
//        dx = x' - cx_d,  dy = y' - cy_d
//        sx =  dx * cosθ + dy * sinθ + cx_s
//        sy = -dx * sinθ + dy * cosθ + cy_s
//   4. 在 (sx, sy) 处执行双线性插值得到目标像素值，彻底消除正向映射导致的空洞。
// 边界处理：
//   - 当旋转角为 90° 整数倍（误差 <= 1e-6°）时自动走无损 rotate90，避免插值模糊。
//   - 非整数角旋转时，越界区域按 borderMode 处理（默认 Zero 输出透明黑且边缘羽化）。
// 时间复杂度：O(W_out * H_out)，空间复杂度：O(W_out * H_out)
// ============================================================================
ImageBuffer rotateArbitrary(const ImageBuffer &src, double angleDegrees,
                            bool expandCanvas, BorderMode borderMode)
{
    if (src.empty()) return {};

    // 特殊角度优化：若为 90° 整数倍且允许扩展画布（或为 0°/180° 尺寸不变），直接无损旋转
    int exactQuarterTurns = 0;
    if (tryMatchQuarterTurn(angleDegrees, exactQuarterTurns)) {
        if (expandCanvas || exactQuarterTurns == 0 || exactQuarterTurns == 2) {
            return rotate90(src, exactQuarterTurns);
        }
    }

    const int srcW = src.width();
    const int srcH = src.height();
    const double rad = angleDegrees * kPi / 180.0;
    const double cosA = std::cos(rad);
    const double sinA = std::sin(rad);

    int outW = srcW;
    int outH = srcH;
    computeRotatedCanvasSize(srcW, srcH, rad, expandCanvas, outW, outH);

    ImageBuffer dst(outW, outH);
    const double srcCx = 0.5 * (srcW - 1);
    const double srcCy = 0.5 * (srcH - 1);
    const double dstCx = 0.5 * (outW - 1);
    const double dstCy = 0.5 * (outH - 1);

    // 逐行反向映射：利用增量形式消除内层乘法，并对图像内部像素使用 8 位定点双线性插值加速
    // 对固定 dy：
    //   sx(x') = (x' - dstCx) * cosA + dy * sinA + srcCx
    //   sy(x') = -(x' - dstCx) * sinA + dy * cosA + srcCy
    const std::uint8_t *srcBase = src.data();
    const std::size_t srcStride = static_cast<std::size_t>(srcW) * 4;
    const double srcWD = static_cast<double>(srcW);
    const double srcHD = static_cast<double>(srcH);
    const int maxInteriorX = srcW - 1;
    const int maxInteriorY = srcH - 1;

    for (int y = 0; y < outH; ++y) {
        const double dy = static_cast<double>(y) - dstCy;
        double sx = (-dstCx) * cosA + dy * sinA + srcCx;
        double sy = (dstCx) * sinA + dy * cosA + srcCy;
        std::uint8_t *dstRow = dst.row(y);

        for (int x = 0; x < outW; ++x) {
            // 快速跳过完全越界的透明区域（ImageBuffer 分配时已清零）
            if (borderMode == BorderMode::Zero &&
                (sx <= -1.0 || sy <= -1.0 || sx >= srcWD || sy >= srcHD)) {
                sx += cosA;
                sy -= sinA;
                continue;
            }

            std::uint8_t *dp = dstRow + static_cast<std::size_t>(x) * 4;
            const int x0 = static_cast<int>(std::floor(sx));
            const int y0 = static_cast<int>(std::floor(sy));

            // 内部热路径：定点数（Q8.8 -> Q16）双线性插值，零分支、无浮点 clamp
            if (x0 >= 0 && y0 >= 0 && x0 < maxInteriorX && y0 < maxInteriorY) {
                const std::uint32_t fx = static_cast<std::uint32_t>((sx - static_cast<double>(x0)) * 256.0 + 0.5);
                const std::uint32_t fy = static_cast<std::uint32_t>((sy - static_cast<double>(y0)) * 256.0 + 0.5);
                const std::uint32_t invFx = 256u - fx;
                const std::uint32_t invFy = 256u - fy;

                const std::uint32_t w00 = invFx * invFy;
                const std::uint32_t w10 = fx * invFy;
                const std::uint32_t w01 = invFx * fy;
                const std::uint32_t w11 = fx * fy;

                const std::uint8_t *p00 = srcBase + static_cast<std::size_t>(y0) * srcStride + static_cast<std::size_t>(x0) * 4;
                const std::uint8_t *p10 = p00 + 4;
                const std::uint8_t *p01 = p00 + srcStride;
                const std::uint8_t *p11 = p01 + 4;

                dp[0] = static_cast<std::uint8_t>((w00 * p00[0] + w10 * p10[0] + w01 * p01[0] + w11 * p11[0] + 32768u) >> 16);
                dp[1] = static_cast<std::uint8_t>((w00 * p00[1] + w10 * p10[1] + w01 * p01[1] + w11 * p11[1] + 32768u) >> 16);
                dp[2] = static_cast<std::uint8_t>((w00 * p00[2] + w10 * p10[2] + w01 * p01[2] + w11 * p11[2] + 32768u) >> 16);
                dp[3] = static_cast<std::uint8_t>((w00 * p00[3] + w10 * p10[3] + w01 * p01[3] + w11 * p11[3] + 32768u) >> 16);
            } else {
                sampleBilinear(src, sx, sy, borderMode, dp);
            }

            sx += cosA;
            sy -= sinA;
        }
    }

    return dst;
}

// ============================================================================
// 算法名称：双线性插值图像缩放（Bilinear Resize，像素中心对齐）
// 数学公式：
//   目标像素 (x', y') 映射到源图的连续坐标：
//     sx = (x' + 0.5) * (W_src / W_dst) - 0.5
//     sy = (y' + 0.5) * (H_src / H_dst) - 0.5
//   预先计算每列的 x0/x1 与 8 位定点水平权重 fx，避免内层重复计算浮点坐标。
// 边界处理：边缘采用 BorderMode::Clamp 钳位，保证四角色彩准确。
// 时间复杂度：O(W_dst * H_dst)，空间复杂度：O(W_dst * H_dst)
// ============================================================================
ImageBuffer resizeBilinear(const ImageBuffer &src, int dstWidth, int dstHeight)
{
    if (src.empty() || dstWidth <= 0 || dstHeight <= 0) return {};
    if (dstWidth == src.width() && dstHeight == src.height()) return src.clone();

    const int srcW = src.width();
    const int srcH = src.height();
    ImageBuffer dst(dstWidth, dstHeight);

    const double scaleX = static_cast<double>(srcW) / static_cast<double>(dstWidth);
    const double scaleY = static_cast<double>(srcH) / static_cast<double>(dstHeight);

    // 预计算水平方向采样索引与 Q8 权重
    std::vector<int> x0Table(static_cast<std::size_t>(dstWidth));
    std::vector<int> x1Table(static_cast<std::size_t>(dstWidth));
    std::vector<std::uint32_t> fxTable(static_cast<std::size_t>(dstWidth));

    for (int x = 0; x < dstWidth; ++x) {
        const double sx = std::clamp((static_cast<double>(x) + 0.5) * scaleX - 0.5,
                                     0.0, static_cast<double>(srcW - 1));
        const int x0 = static_cast<int>(std::floor(sx));
        const int x1 = std::min(x0 + 1, srcW - 1);
        x0Table[static_cast<std::size_t>(x)] = x0;
        x1Table[static_cast<std::size_t>(x)] = x1;
        fxTable[static_cast<std::size_t>(x)] =
            static_cast<std::uint32_t>((sx - static_cast<double>(x0)) * 256.0 + 0.5);
    }

    for (int y = 0; y < dstHeight; ++y) {
        const double sy = std::clamp((static_cast<double>(y) + 0.5) * scaleY - 0.5,
                                     0.0, static_cast<double>(srcH - 1));
        const int y0 = static_cast<int>(std::floor(sy));
        const int y1 = std::min(y0 + 1, srcH - 1);
        const std::uint32_t fy =
            static_cast<std::uint32_t>((sy - static_cast<double>(y0)) * 256.0 + 0.5);
        const std::uint32_t invFy = 256u - fy;

        const std::uint8_t *row0 = src.row(y0);
        const std::uint8_t *row1 = src.row(y1);
        std::uint8_t *dstRow = dst.row(y);

        for (int x = 0; x < dstWidth; ++x) {
            const std::size_t xi = static_cast<std::size_t>(x);
            const std::size_t off0 = static_cast<std::size_t>(x0Table[xi]) * 4;
            const std::size_t off1 = static_cast<std::size_t>(x1Table[xi]) * 4;
            const std::uint32_t fx = fxTable[xi];
            const std::uint32_t invFx = 256u - fx;

            const std::uint32_t w00 = invFx * invFy;
            const std::uint32_t w10 = fx * invFy;
            const std::uint32_t w01 = invFx * fy;
            const std::uint32_t w11 = fx * fy;

            const std::uint8_t *p00 = row0 + off0;
            const std::uint8_t *p10 = row0 + off1;
            const std::uint8_t *p01 = row1 + off0;
            const std::uint8_t *p11 = row1 + off1;
            std::uint8_t *dp = dstRow + xi * 4;

            dp[0] = static_cast<std::uint8_t>((w00 * p00[0] + w10 * p10[0] + w01 * p01[0] + w11 * p11[0] + 32768u) >> 16);
            dp[1] = static_cast<std::uint8_t>((w00 * p00[1] + w10 * p10[1] + w01 * p01[1] + w11 * p11[1] + 32768u) >> 16);
            dp[2] = static_cast<std::uint8_t>((w00 * p00[2] + w10 * p10[2] + w01 * p01[2] + w11 * p11[2] + 32768u) >> 16);
            dp[3] = static_cast<std::uint8_t>((w00 * p00[3] + w10 * p10[3] + w01 * p01[3] + w11 * p11[3] + 32768u) >> 16);
        }
    }

    return dst;
}

ImageBuffer makePreviewBuffer(const ImageBuffer &src, int maxLongEdge)
{
    if (src.empty() || maxLongEdge <= 0) return {};
    const int longEdge = std::max(src.width(), src.height());
    if (longEdge <= maxLongEdge) return src.clone();

    const double ratio = static_cast<double>(maxLongEdge) / static_cast<double>(longEdge);
    const int dstW = std::max(1, static_cast<int>(std::round(src.width() * ratio)));
    const int dstH = std::max(1, static_cast<int>(std::round(src.height() * ratio)));
    return resizeBilinear(src, dstW, dstH);
}

void computePreCropSize(int srcWidth, int srcHeight,
                        const GeometryParams &params,
                        int &outWidth, int &outHeight) noexcept
{
    if (srcWidth <= 0 || srcHeight <= 0) {
        outWidth = 0;
        outHeight = 0;
        return;
    }

    int w = srcWidth;
    int h = srcHeight;
    const int turns = normalizeQuarterTurns(params.quarterTurns);
    if (turns == 1 || turns == 3) {
        std::swap(w, h);
    }

    const int beforeFreeW = w;
    const int beforeFreeH = h;
    if (std::fabs(std::fmod(params.freeAngle, 360.0)) > kAngleEpsilon) {
        int exactTurns = 0;
        if (tryMatchQuarterTurn(params.freeAngle, exactTurns) &&
            (params.expandCanvas || exactTurns == 0 || exactTurns == 2)) {
            if (exactTurns == 1 || exactTurns == 3) std::swap(w, h);
        } else {
            const double rad = params.freeAngle * kPi / 180.0;
            computeRotatedCanvasSize(beforeFreeW, beforeFreeH, rad, params.expandCanvas, w, h);
            if (params.autoCropAfterRotate) {
                const CropRect inscribed = maxInscribedRectAfterRotation(
                    beforeFreeW, beforeFreeH, w, h, params.freeAngle);
                w = inscribed.width;
                h = inscribed.height;
            }
        }
    }

    outWidth = w;
    outHeight = h;
}

void computeOutputSize(int srcWidth, int srcHeight,
                       const GeometryParams &params,
                       int &outWidth, int &outHeight) noexcept
{
    int preW = 0, preH = 0;
    computePreCropSize(srcWidth, srcHeight, params, preW, preH);
    if (preW <= 0 || preH <= 0) {
        outWidth = 0;
        outHeight = 0;
        return;
    }
    if (params.cropEnabled && !params.crop.isFull()) {
        const CropRect r = toPixelRect(params.crop, preW, preH);
        outWidth = r.width;
        outHeight = r.height;
    } else {
        outWidth = preW;
        outHeight = preH;
    }
}

ImageBuffer applyGeometry(const ImageBuffer &src, const GeometryParams &params)
{
    if (src.empty()) return {};
    if (params.isIdentity()) return src.clone();

    ImageBuffer current = src;

    // 1. 90° 整数倍无损旋转
    const int turns = normalizeQuarterTurns(params.quarterTurns);
    if (turns != 0) {
        current = rotate90(current, turns);
    }

    // 2. 水平 / 垂直镜像翻转
    if (params.flipHorizontal) {
        current = flipHorizontal(current);
    }
    if (params.flipVertical) {
        current = flipVertical(current);
    }

    // 3. 任意角度旋转（反向映射 + 双线性插值）
    if (std::fabs(std::fmod(params.freeAngle, 360.0)) > kAngleEpsilon) {
        const int beforeW = current.width();
        const int beforeH = current.height();
        current = rotateArbitrary(current, params.freeAngle, params.expandCanvas, BorderMode::Zero);

        // 可选：自动裁切旋转产生的四角黑边（保留同比例最大内接矩形）
        int exactTurns = 0;
        const bool losslessRightAngle = tryMatchQuarterTurn(params.freeAngle, exactTurns) &&
                                        (params.expandCanvas || exactTurns == 0 || exactTurns == 2);
        if (params.autoCropAfterRotate && !losslessRightAngle) {
            const CropRect inscribed = maxInscribedRectAfterRotation(
                beforeW, beforeH, current.width(), current.height(), params.freeAngle);
            current = crop(current, inscribed);
        }
    }

    // 4. 矩形 ROI 裁剪（作用于旋转/翻转后的画布坐标系）
    if (params.cropEnabled && !params.crop.isFull()) {
        current = cropNormalized(current, params.crop);
    }

    return current;
}

} // namespace geometry
} // namespace dsp

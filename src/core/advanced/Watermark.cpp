#include "core/advanced/Watermark.h"

#include "core/basic/Geometry.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dsp {
namespace watermark {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kAngleEps = 1e-4;

double clamp01(double v) noexcept
{
    return std::clamp(v, 0.0, 1.0);
}

// 将任意角度归一化到 (-180, 180]
double normalizeAngle(double angleDegrees) noexcept
{
    double a = std::fmod(angleDegrees, 360.0);
    if (a <= -180.0) a += 360.0;
    if (a > 180.0) a -= 360.0;
    return a;
}

} // namespace

bool TextOverlayParams::isActive() const noexcept
{
    return enabled && stamp && !stamp->empty() && opacity > 1e-6;
}

bool WatermarkParams::isActive() const noexcept
{
    return enabled && stamp && !stamp->empty() && opacity > 1e-6;
}

// ============================================================================
// 算法名称：直通 Alpha 转预乘 Alpha（Straight to Premultiplied Alpha）
// 数学公式：
//   对于每个像素 (R, G, B, A)：
//     R_pm = round(R * A / 255)
//     G_pm = round(G * A / 255)
//     B_pm = round(B * A / 255)
//     A_pm = A
// 原理说明：
//   在带透明通道的文字/图标进行双线性缩放或旋转插值前先转预乘 Alpha，
//   可避免透明黑背景 (0, 0, 0, 0) 的 RGB 值渗入前景边缘，彻底消除旋转黑边伪影。
// 边界处理：逐像素独立运算，无越界访问。
// 时间复杂度：O(W * H)，空间复杂度：O(W * H)
// ============================================================================
ImageBuffer premultiplyAlpha(const ImageBuffer &src)
{
    if (src.empty()) return {};
    ImageBuffer dst(src.width(), src.height());
    const std::uint8_t *sp = src.data();
    std::uint8_t *dp = dst.data();
    const std::size_t n = src.byteCount();

    for (std::size_t i = 0; i < n; i += 4) {
        const std::uint32_t a = sp[i + 3];
        if (a == 0u) {
            dp[i + 0] = 0;
            dp[i + 1] = 0;
            dp[i + 2] = 0;
            dp[i + 3] = 0;
        } else if (a == 255u) {
            dp[i + 0] = sp[i + 0];
            dp[i + 1] = sp[i + 1];
            dp[i + 2] = sp[i + 2];
            dp[i + 3] = 255;
        } else {
            dp[i + 0] = static_cast<std::uint8_t>((static_cast<std::uint32_t>(sp[i + 0]) * a + 127u) / 255u);
            dp[i + 1] = static_cast<std::uint8_t>((static_cast<std::uint32_t>(sp[i + 1]) * a + 127u) / 255u);
            dp[i + 2] = static_cast<std::uint8_t>((static_cast<std::uint32_t>(sp[i + 2]) * a + 127u) / 255u);
            dp[i + 3] = static_cast<std::uint8_t>(a);
        }
    }
    return dst;
}

// ============================================================================
// 算法名称：预乘 Alpha 还原直通 Alpha（Premultiplied to Straight Alpha）
// 数学公式：
//   当 A == 0：输出 (0, 0, 0, 0)
//   当 A > 0 ：C = clamp8(C_pm * 255.0 / A)，C ∈ {R, G, B}
// 边界处理：逐像素独立运算，对 A == 0 避免除零并强制清零 RGB。
// 时间复杂度：O(W * H)，空间复杂度：O(W * H)
// ============================================================================
ImageBuffer unpremultiplyAlpha(const ImageBuffer &src)
{
    if (src.empty()) return {};
    ImageBuffer dst(src.width(), src.height());
    const std::uint8_t *sp = src.data();
    std::uint8_t *dp = dst.data();
    const std::size_t n = src.byteCount();

    for (std::size_t i = 0; i < n; i += 4) {
        const std::uint32_t a = sp[i + 3];
        if (a == 0u) {
            dp[i + 0] = 0;
            dp[i + 1] = 0;
            dp[i + 2] = 0;
            dp[i + 3] = 0;
        } else if (a == 255u) {
            dp[i + 0] = sp[i + 0];
            dp[i + 1] = sp[i + 1];
            dp[i + 2] = sp[i + 2];
            dp[i + 3] = 255;
        } else {
            const double invA = 255.0 / static_cast<double>(a);
            dp[i + 0] = clamp8(static_cast<double>(sp[i + 0]) * invA);
            dp[i + 1] = clamp8(static_cast<double>(sp[i + 1]) * invA);
            dp[i + 2] = clamp8(static_cast<double>(sp[i + 2]) * invA);
            dp[i + 3] = static_cast<std::uint8_t>(a);
        }
    }
    return dst;
}

// ============================================================================
// 算法名称：预乘 Alpha 双线性印章缩放
// 流程：直通 -> premultiplyAlpha -> geometry::resizeBilinear -> unpremultiplyAlpha
// 边界处理：目标尺寸非法返回空缓冲；尺寸不变时直接拷贝原图。
// 时间复杂度：O(W_src * H_src + W_dst * H_dst)
// ============================================================================
ImageBuffer resizeStamp(const ImageBuffer &stamp, int dstWidth, int dstHeight)
{
    if (stamp.empty() || dstWidth <= 0 || dstHeight <= 0) return {};
    if (stamp.width() == dstWidth && stamp.height() == dstHeight) return stamp.clone();

    const ImageBuffer pm = premultiplyAlpha(stamp);
    const ImageBuffer resizedPm = geometry::resizeBilinear(pm, dstWidth, dstHeight);
    return unpremultiplyAlpha(resizedPm);
}

// ============================================================================
// 算法名称：预乘 Alpha 印章旋转
// 流程：
//   1. 将角度归一化至 (-180°, 180°]；
//   2. 近似 0° 直接拷贝；近似 ±90° / ±180° 调用无损 geometry::rotate90；
//   3. 其余任意角采用预乘 Alpha -> geometry::rotateArbitrary(expandCanvas=true, Zero)
//      -> 反预乘还原直通 Alpha，保证透明边缘无黑边且内容不裁切。
// 时间复杂度：O(W_out * H_out)
// ============================================================================
ImageBuffer rotateStamp(const ImageBuffer &stamp, double angleDegrees)
{
    if (stamp.empty()) return {};

    const double norm = normalizeAngle(angleDegrees);
    if (std::fabs(norm) < kAngleEps) {
        return stamp.clone();
    }
    if (std::fabs(norm - 90.0) < kAngleEps) {
        return geometry::rotate90(stamp, 1);
    }
    if (std::fabs(norm + 90.0) < kAngleEps) {
        return geometry::rotate90(stamp, 3);
    }
    if (std::fabs(std::fabs(norm) - 180.0) < kAngleEps) {
        return geometry::rotate90(stamp, 2);
    }

    const ImageBuffer pm = premultiplyAlpha(stamp);
    const ImageBuffer rotatedPm = geometry::rotateArbitrary(pm, norm, true, BorderMode::Zero);
    return unpremultiplyAlpha(rotatedPm);
}

// ============================================================================
// 算法名称：Porter-Duff Source-Over 像素级 Alpha 混合（Alpha Blending）
// 数学公式：
//   令有效源不透明度 α_s = (A_s / 255) * ω，目标不透明度 α_d = A_d / 255，其中 ω ∈ [0, 1]：
//     α_o = α_s + α_d * (1 - α_s)
//     C_o = (C_s * α_s + C_d * α_d * (1 - α_s)) / α_o,  C ∈ {R, G, B}
//     A_o = clamp8(255 * α_o)
//   当目标像素完全不透明（A_d = 255, α_d = 1）时化简为快速路径：
//     C_o = C_s * α_s + C_d * (1 - α_s),  A_o = 255
// 边界处理：先计算源图在目标画布上的交集矩形 [startX, endX) × [startY, endY)，
//           负坐标与超出目标右下边界部分自动裁切，内层循环零越界分支。
// 时间复杂度：O(W_overlap * H_overlap)，空间复杂度：O(1)（原地合成）
// ============================================================================
void compositeAlpha(ImageBuffer &dst,
                    const ImageBuffer &src,
                    int dstX,
                    int dstY,
                    double opacity)
{
    const double clampedOpacity = clamp01(opacity);
    if (dst.empty() || src.empty() || clampedOpacity <= 1e-6) return;

    const int startX = std::max(0, dstX);
    const int startY = std::max(0, dstY);
    const int endX = std::min(dst.width(), dstX + src.width());
    const int endY = std::min(dst.height(), dstY + src.height());
    if (startX >= endX || startY >= endY) return;

    const double alphaScale = clampedOpacity / 255.0;

    for (int y = startY; y < endY; ++y) {
        const int sy = y - dstY;
        const std::uint8_t *srcRow = src.row(sy);
        std::uint8_t *dstRow = dst.row(y);

        for (int x = startX; x < endX; ++x) {
            const int sx = x - dstX;
            const std::uint8_t *sp = srcRow + static_cast<std::size_t>(sx) * 4;
            const std::uint8_t srcAlphaByte = sp[3];
            if (srcAlphaByte == 0) continue;

            const double sa = static_cast<double>(srcAlphaByte) * alphaScale;
            std::uint8_t *dp = dstRow + static_cast<std::size_t>(x) * 4;
            const std::uint8_t dstAlphaByte = dp[3];

            if (dstAlphaByte == 255) {
                // 常见不透明底图快路径
                if (sa >= 1.0 - 1e-6) {
                    dp[0] = sp[0];
                    dp[1] = sp[1];
                    dp[2] = sp[2];
                    dp[3] = 255;
                } else {
                    const double invSa = 1.0 - sa;
                    dp[0] = clamp8(static_cast<double>(sp[0]) * sa + static_cast<double>(dp[0]) * invSa);
                    dp[1] = clamp8(static_cast<double>(sp[1]) * sa + static_cast<double>(dp[1]) * invSa);
                    dp[2] = clamp8(static_cast<double>(sp[2]) * sa + static_cast<double>(dp[2]) * invSa);
                    dp[3] = 255;
                }
            } else {
                // 通用 Porter-Duff Source-Over（正确处理旋转黑角/透明底图）
                const double da = static_cast<double>(dstAlphaByte) / 255.0;
                const double dWeight = da * (1.0 - sa);
                const double outA = sa + dWeight;
                if (outA <= 1e-9) {
                    dp[0] = 0;
                    dp[1] = 0;
                    dp[2] = 0;
                    dp[3] = 0;
                } else {
                    const double invOutA = 1.0 / outA;
                    dp[0] = clamp8((static_cast<double>(sp[0]) * sa + static_cast<double>(dp[0]) * dWeight) * invOutA);
                    dp[1] = clamp8((static_cast<double>(sp[1]) * sa + static_cast<double>(dp[1]) * dWeight) * invOutA);
                    dp[2] = clamp8((static_cast<double>(sp[2]) * sa + static_cast<double>(dp[2]) * dWeight) * invOutA);
                    dp[3] = clamp8(outA * 255.0);
                }
            }
        }
    }
}

// ============================================================================
// 算法名称：文字图层自由定位叠加
// 数学公式：
//   center = (clamp01(posX) * W, clamp01(posY) * H)
//   dstTopLeft = round(center - (rotW / 2, rotH / 2))
//   经 rotateStamp 旋转印章后调用 compositeAlpha 合成至画布。
// 边界处理：超出画布的文字边缘由 compositeAlpha 自动裁切，不越界。
// 时间复杂度：O(W_rot * H_rot)
// ============================================================================
void applyTextOverlayInPlace(ImageBuffer &canvas, const TextOverlayParams &params)
{
    if (canvas.empty() || !params.isActive()) return;

    const ImageBuffer rot = rotateStamp(*params.stamp, params.angle);
    if (rot.empty()) return;

    const double cx = clamp01(params.posX) * static_cast<double>(canvas.width());
    const double cy = clamp01(params.posY) * static_cast<double>(canvas.height());
    const int dstX = static_cast<int>(std::lround(cx - static_cast<double>(rot.width()) * 0.5));
    const int dstY = static_cast<int>(std::lround(cy - static_cast<double>(rot.height()) * 0.5));

    compositeAlpha(canvas, rot, dstX, dstY, params.opacity / 100.0);
}

ImageBuffer applyTextOverlay(const ImageBuffer &src, const TextOverlayParams &params)
{
    if (src.empty()) return {};
    ImageBuffer dst = src.clone();
    applyTextOverlayInPlace(dst, params);
    return dst;
}

void applyTextOverlaysInPlace(ImageBuffer &canvas, const std::vector<TextOverlayParams> &layers)
{
    if (canvas.empty() || layers.empty()) return;
    for (const auto &layer : layers) {
        if (layer.isActive()) {
            applyTextOverlayInPlace(canvas, layer);
        }
    }
}

ImageBuffer applyTextOverlays(const ImageBuffer &src, const std::vector<TextOverlayParams> &layers)
{
    if (src.empty()) return {};
    ImageBuffer dst = src.clone();
    applyTextOverlaysInPlace(dst, layers);
    return dst;
}

// ============================================================================
// 算法名称：可见水印叠加（单点定位 / 旋转正交晶格平铺）
// 数学公式（旋转平铺模式）：
//   令画布中心 c = ((W - 1)/2, (H - 1)/2)，顺时针旋转角 θ = angle * π / 180：
//     晶格基向量 u = (cos θ, sin θ)，v = (-sin θ, cos θ)
//     晶格周期   P_x = baseW + gapX，P_y = baseH + gapY
//   第 (i, j) 个格点在画布中的中心位置（开启错位时奇数行偏移 0.5 * P_x）：
//     p(i, j) = c + (i * P_x + δ_x(j)) * u + (j * P_y) * v
//   通过将画布四个顶点投影至 (u, v) 轴计算精确格点索引范围 [iMin, iMax] × [jMin, jMax]，
//   印章仅旋转一次并复用，逐格点执行 Alpha 混合。
// 边界处理：格点索引外扩半个印章加一个周期保证四角无遗漏；越界像素由 compositeAlpha 裁切。
// 时间复杂度：O(W_rot * H_rot + N_visible_tiles * W_rot * H_rot)
// ============================================================================
void applyWatermarkInPlace(ImageBuffer &canvas, const WatermarkParams &params)
{
    if (canvas.empty() || !params.isActive()) return;

    const int canvasW = canvas.width();
    const int canvasH = canvas.height();
    const double refEdge = static_cast<double>(std::min(canvasW, canvasH));
    const double opacity = clamp01(params.opacity / 100.0);

    // 1. 准备未旋转的基础印章（图标水印按画布短边百分比等比缩放）
    ImageBuffer scaledHolder;
    const ImageBuffer *basePtr = params.stamp.get();
    if (params.scaleStampToTarget) {
        const int srcW = basePtr->width();
        const int srcH = basePtr->height();
        const int srcLong = std::max(srcW, srcH);
        const double pct = std::clamp(params.targetScale, 5.0, 60.0) / 100.0;
        const int targetLong = std::max(8, static_cast<int>(std::lround(refEdge * pct)));
        const double ratio = static_cast<double>(targetLong) / static_cast<double>(srcLong);
        const int targetW = std::max(1, static_cast<int>(std::lround(static_cast<double>(srcW) * ratio)));
        const int targetH = std::max(1, static_cast<int>(std::lround(static_cast<double>(srcH) * ratio)));
        scaledHolder = resizeStamp(*basePtr, targetW, targetH);
        basePtr = &scaledHolder;
    }

    if (!basePtr || basePtr->empty()) return;

    // 2. 印章仅旋转一次
    const ImageBuffer rotStamp = rotateStamp(*basePtr, params.angle);
    if (rotStamp.empty()) return;

    const int rotW = rotStamp.width();
    const int rotH = rotStamp.height();

    // 3. 单点定位模式
    if (params.mode == WatermarkMode::Single) {
        const double cx = clamp01(params.posX) * static_cast<double>(canvasW);
        const double cy = clamp01(params.posY) * static_cast<double>(canvasH);
        const int dstX = static_cast<int>(std::lround(cx - static_cast<double>(rotW) * 0.5));
        const int dstY = static_cast<int>(std::lround(cy - static_cast<double>(rotH) * 0.5));
        compositeAlpha(canvas, rotStamp, dstX, dstY, opacity);
        return;
    }

    // 4. 旋转正交晶格平铺模式
    const double baseW = static_cast<double>(basePtr->width());
    const double baseH = static_cast<double>(basePtr->height());
    const double gapX = std::max(0.0, std::clamp(params.spacingX, 0.0, 600.0) * refEdge / 1000.0);
    const double gapY = std::max(0.0, std::clamp(params.spacingY, 0.0, 600.0) * refEdge / 1000.0);
    const double stepX = std::max(1.0, baseW + gapX);
    const double stepY = std::max(1.0, baseH + gapY);

    const double theta = normalizeAngle(params.angle) * (kPi / 180.0);
    const double ux = std::cos(theta);
    const double uy = std::sin(theta);
    const double vx = -uy;
    const double vy = ux;

    const double cx = static_cast<double>(canvasW - 1) * 0.5;
    const double cy = static_cast<double>(canvasH - 1) * 0.5;

    // 投影画布四个顶点至旋转晶格坐标轴 (u, v)，确保全图四角均被覆盖
    const double corners[4][2] = {
        {0.0, 0.0},
        {static_cast<double>(canvasW), 0.0},
        {0.0, static_cast<double>(canvasH)},
        {static_cast<double>(canvasW), static_cast<double>(canvasH)}
    };
    double minU = 0.0, maxU = 0.0, minV = 0.0, maxV = 0.0;
    for (int k = 0; k < 4; ++k) {
        const double dx = corners[k][0] - cx;
        const double dy = corners[k][1] - cy;
        const double pu = dx * ux + dy * uy;
        const double pv = dx * vx + dy * vy;
        if (k == 0) {
            minU = maxU = pu;
            minV = maxV = pv;
        } else {
            minU = std::min(minU, pu);
            maxU = std::max(maxU, pu);
            minV = std::min(minV, pv);
            maxV = std::max(maxV, pv);
        }
    }

    const double marginU = baseW * 0.5 + stepX;
    const double marginV = baseH * 0.5 + stepY;
    const int jMin = static_cast<int>(std::floor((minV - marginV) / stepY));
    const int jMax = static_cast<int>(std::ceil((maxV + marginV) / stepY));
    const int iMin = static_cast<int>(std::floor((minU - marginU) / stepX)) - 1;
    const int iMax = static_cast<int>(std::ceil((maxU + marginU) / stepX)) + 1;

    for (int j = jMin; j <= jMax; ++j) {
        const double rowOffset = (params.stagger && ((j & 1) != 0)) ? (0.5 * stepX) : 0.0;
        const double v = static_cast<double>(j) * stepY;

        for (int i = iMin; i <= iMax; ++i) {
            const double u = static_cast<double>(i) * stepX + rowOffset;
            const double tileCx = cx + u * ux + v * vx;
            const double tileCy = cy + u * uy + v * vy;
            const int dstX = static_cast<int>(std::lround(tileCx - static_cast<double>(rotW) * 0.5));
            const int dstY = static_cast<int>(std::lround(tileCy - static_cast<double>(rotH) * 0.5));

            if (dstX + rotW <= 0 || dstY + rotH <= 0 || dstX >= canvasW || dstY >= canvasH) {
                continue;
            }
            compositeAlpha(canvas, rotStamp, dstX, dstY, opacity);
        }
    }
}

ImageBuffer applyWatermark(const ImageBuffer &src, const WatermarkParams &params)
{
    if (src.empty()) return {};
    ImageBuffer dst = src.clone();
    applyWatermarkInPlace(dst, params);
    return dst;
}

} // namespace watermark
} // namespace dsp

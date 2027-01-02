#include "core/ColorSpace.h"
#include "core/ImageBuffer.h"
#include "core/Pipeline.h"
#include "core/advanced/Dehaze.h"
#include "core/advanced/FaceBeauty.h"
#include "core/advanced/Watermark.h"
#include "core/basic/ColorAdjust.h"
#include "core/basic/Geometry.h"
#include "core/basic/SpatialFilter.h"
#include "core/basic/Tone.h"

#include <cmath>
#include <cstdio>

static int g_failures = 0;

#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        if (!(cond)) {                                                          \
            std::printf("FAIL: %s (line %d)\n", msg, __LINE__);                 \
            ++g_failures;                                                       \
        }                                                                       \
    } while (0)

static void testImageBuffer()
{
    dsp::ImageBuffer buf(4, 3);
    CHECK(buf.width() == 4 && buf.height() == 3, "size");
    CHECK(buf.byteCount() == 4u * 3u * 4u, "byteCount");
    buf.fill(10, 20, 30, 255);
    const std::uint8_t *p = buf.pixel(2, 1);
    CHECK(p[0] == 10 && p[1] == 20 && p[2] == 30 && p[3] == 255, "fill");

    CHECK(dsp::sampleIndex(-1, 5, dsp::BorderMode::Clamp) == 0, "Clamp left");
    CHECK(dsp::sampleIndex(5, 5, dsp::BorderMode::Clamp) == 4, "Clamp right");
    CHECK(dsp::sampleIndex(-1, 5, dsp::BorderMode::Mirror) == 1, "Mirror left");
    CHECK(dsp::sampleIndex(5, 5, dsp::BorderMode::Mirror) == 3, "Mirror right");
    CHECK(dsp::sampleIndex(-1, 1, dsp::BorderMode::Mirror) == 0, "Mirror size=1");
    CHECK(dsp::sampleIndex(1, 1, dsp::BorderMode::Mirror) == 0, "Mirror size=1 right");
    CHECK(dsp::sampleIndex(-1, 5, dsp::BorderMode::Zero) == -1, "Zero");
}

static void testColorSpace()
{
    const double eps = 1e-6;
    for (int i = 0; i < 20; ++i) {
        const double r = i / 19.0, g = 1.0 - r, b = 0.5 * r;
        const dsp::color::HSL hsl = dsp::color::rgbToHsl(r, g, b);
        double rr, gg, bb;
        dsp::color::hslToRgb(hsl, rr, gg, bb);
        CHECK(std::fabs(rr - r) < eps && std::fabs(gg - g) < eps && std::fabs(bb - b) < eps,
              "RGB <-> HSL");
    }

    {
        double r, g, b;
        const dsp::color::HSV hsv{120.0, 0.5, 0.8};
        dsp::color::hsvToRgb(hsv, r, g, b);
        const dsp::color::HSV back = dsp::color::rgbToHsv(r, g, b);
        CHECK(std::fabs(back.h - 120.0) < 1e-3 && std::fabs(back.s - 0.5) < 1e-3 &&
                  std::fabs(back.v - 0.8) < 1e-3,
              "RGB <-> HSV");
    }

    // YCbCr 转换允许 ±1 的量化误差
    for (int i = 0; i < 256; i += 15) {
        const std::uint8_t r = static_cast<std::uint8_t>(i);
        const std::uint8_t g = static_cast<std::uint8_t>(255 - i);
        const std::uint8_t b = static_cast<std::uint8_t>(i / 2);
        const dsp::color::YCbCr c = dsp::color::rgbToYCbCr(r, g, b);
        std::uint8_t rr, gg, bb;
        dsp::color::yCbCrToRgb(c, rr, gg, bb);
        CHECK(std::abs(rr - r) <= 1 && std::abs(gg - g) <= 1 && std::abs(bb - b) <= 1,
              "RGB <-> YCbCr");
    }
}

static void testGeometry()
{
    using namespace dsp::geometry;

    // 构造 4x3 测试图，每个像素具有唯一 RGBA 值便于验证坐标映射
    dsp::ImageBuffer src(4, 3);
    for (int y = 0; y < src.height(); ++y) {
        for (int x = 0; x < src.width(); ++x) {
            std::uint8_t *p = src.pixel(x, y);
            p[0] = static_cast<std::uint8_t>(x * 50);
            p[1] = static_cast<std::uint8_t>(y * 80);
            p[2] = static_cast<std::uint8_t>(x + y * 10);
            p[3] = 255;
        }
    }

    // 1. 矩形 ROI 裁剪与越界截断
    {
        const dsp::ImageBuffer cropped = crop(src, CropRect{1, 1, 2, 2});
        CHECK(cropped.width() == 2 && cropped.height() == 2, "crop size");
        CHECK(cropped.pixel(0, 0)[0] == 50 && cropped.pixel(0, 0)[1] == 80, "crop (0,0)");
        CHECK(cropped.pixel(1, 1)[0] == 100 && cropped.pixel(1, 1)[1] == 160, "crop (1,1)");

        // 越界矩形应自动截断到有效区域
        const dsp::ImageBuffer clamped = crop(src, CropRect{-2, -1, 4, 3});
        CHECK(clamped.width() == 2 && clamped.height() == 2, "crop clamped size");
        CHECK(clamped.pixel(0, 0)[0] == 0 && clamped.pixel(0, 0)[1] == 0, "crop clamped origin");

        // 定比居中裁剪计算
        const CropRect r11 = fitAspectRatio(400, 200, 1.0);
        CHECK(r11.x == 100 && r11.y == 0 && r11.width == 200 && r11.height == 200, "fit 1:1");
        const CropRect r169 = fitAspectRatio(1000, 1000, 16.0 / 9.0);
        CHECK(r169.width == 1000 && std::abs(r169.height - 563) <= 1, "fit 16:9");
    }

    // 2. 90° 无损旋转（90° / 180° / 270° 与 4 次还原）
    {
        const dsp::ImageBuffer r90 = rotate90(src, 1);
        CHECK(r90.width() == 3 && r90.height() == 4, "rotate90 size");
        // 原图左上角 (0, 0) 顺时针 90° 后应落到右上角 (2, 0)
        CHECK(r90.pixel(2, 0)[2] == src.pixel(0, 0)[2], "rotate90 top-left -> top-right");
        // 原图右上角 (3, 0) 顺时针 90° 后应落到右下角 (2, 3)
        CHECK(r90.pixel(2, 3)[2] == src.pixel(3, 0)[2], "rotate90 top-right -> bottom-right");

        const dsp::ImageBuffer r180 = rotate90(src, 2);
        CHECK(r180.width() == 4 && r180.height() == 3, "rotate180 size");
        CHECK(r180.pixel(3, 2)[2] == src.pixel(0, 0)[2], "rotate180 origin");

        const dsp::ImageBuffer r270 = rotate90(src, -1);
        CHECK(r270.width() == 3 && r270.height() == 4, "rotate270 size");
        // 原图左上角 (0, 0) 逆时针 90° 后应落到左下角 (0, 3)
        CHECK(r270.pixel(0, 3)[2] == src.pixel(0, 0)[2], "rotate270 top-left -> bottom-left");

        // 顺时针转 90° 四次应与原图完全一致（零损失）
        dsp::ImageBuffer back = rotate90(rotate90(rotate90(r90, 1), 1), 1);
        bool exactEqual = (back.width() == src.width() && back.height() == src.height());
        for (std::size_t i = 0; exactEqual && i < src.byteCount(); ++i) {
            if (back.data()[i] != src.data()[i]) exactEqual = false;
        }
        CHECK(exactEqual, "rotate90 x4 lossless identity");
    }

    // 3. 水平 / 垂直翻转
    {
        const dsp::ImageBuffer fh = flipHorizontal(src);
        CHECK(fh.pixel(0, 0)[2] == src.pixel(3, 0)[2], "flipHorizontal");
        const dsp::ImageBuffer fv = flipVertical(src);
        CHECK(fv.pixel(0, 0)[2] == src.pixel(0, 2)[2], "flipVertical");
    }

    // 4. 双线性插值数学精度验证
    {
        dsp::ImageBuffer quad(2, 2);
        quad.pixel(0, 0)[0] = 0;   quad.pixel(0, 0)[3] = 255;
        quad.pixel(1, 0)[0] = 100; quad.pixel(1, 0)[3] = 255;
        quad.pixel(0, 1)[0] = 200; quad.pixel(0, 1)[3] = 255;
        quad.pixel(1, 1)[0] = 240; quad.pixel(1, 1)[3] = 255;

        std::uint8_t out[4] = {};
        // 中心 (0.5, 0.5) 应为 4 点均值 (0 + 100 + 200 + 240) / 4 = 135
        sampleBilinear(quad, 0.5, 0.5, dsp::BorderMode::Clamp, out);
        CHECK(out[0] == 135 && out[3] == 255, "bilinear center average");

        // (0.25, 0.5): 0.375*0 + 0.125*100 + 0.375*200 + 0.125*240 = 12.5 + 75 + 30 = 117.5 -> 118
        sampleBilinear(quad, 0.25, 0.5, dsp::BorderMode::Clamp, out);
        CHECK(out[0] == 118, "bilinear asymmetric weight");

        // Zero 模式越界采样返回 0
        sampleBilinear(quad, -2.0, -2.0, dsp::BorderMode::Zero, out);
        CHECK(out[0] == 0 && out[3] == 0, "bilinear out-of-bounds zero");
    }

    // 5. 任意角度旋转（反向映射 + 双线性插值）：验证展开画布尺寸、无空洞及自动去黑边
    {
        dsp::ImageBuffer solid(100, 60);
        solid.fill(180, 90, 45, 255);

        // 旋转 30° 且展开画布
        const dsp::ImageBuffer rot30 = rotateArbitrary(solid, 30.0, true, dsp::BorderMode::Zero);
        const int expectedW = static_cast<int>(std::ceil(100 * std::cos(3.14159265358979323846 / 6.0) +
                                                         60 * std::sin(3.14159265358979323846 / 6.0) - 1e-9));
        const int expectedH = static_cast<int>(std::ceil(100 * std::sin(3.14159265358979323846 / 6.0) +
                                                         60 * std::cos(3.14159265358979323846 / 6.0) - 1e-9));
        CHECK(rot30.width() == expectedW && rot30.height() == expectedH, "rotateArbitrary expanded size");

        // 中心像素必须与原图颜色一致，且内部区域无任何空洞
        const std::uint8_t *center = rot30.pixel(rot30.width() / 2, rot30.height() / 2);
        CHECK(center[0] == 180 && center[1] == 90 && center[2] == 45 && center[3] == 255,
              "rotateArbitrary center color");

        // 自动裁切黑边后，所有像素 Alpha 均应为 255（零黑边、零空洞）
        GeometryParams autoParams;
        autoParams.freeAngle = 20.0;
        autoParams.expandCanvas = true;
        autoParams.autoCropAfterRotate = true;
        const dsp::ImageBuffer clean = applyGeometry(solid, autoParams);
        CHECK(clean.width() > 0 && clean.height() > 0, "autoCropAfterRotate non-empty");
        bool allOpaque = true;
        for (int y = 0; y < clean.height() && allOpaque; ++y) {
            for (int x = 0; x < clean.width(); ++x) {
                const std::uint8_t *p = clean.pixel(x, y);
                if (p[3] != 255 || p[0] != 180 || p[1] != 90 || p[2] != 45) {
                    allOpaque = false;
                    break;
                }
            }
        }
        CHECK(allOpaque, "autoCropAfterRotate zero black border & zero holes");

        // 特殊角 90° 应自动走无损路径，与 rotate90 逐字节一致
        const dsp::ImageBuffer rotArb90 = rotateArbitrary(src, 90.0, true, dsp::BorderMode::Zero);
        const dsp::ImageBuffer rotLossless90 = rotate90(src, 1);
        bool match90 = (rotArb90.width() == rotLossless90.width() &&
                        rotArb90.height() == rotLossless90.height());
        for (std::size_t i = 0; match90 && i < rotLossless90.byteCount(); ++i) {
            if (rotArb90.data()[i] != rotLossless90.data()[i]) match90 = false;
        }
        CHECK(match90, "rotateArbitrary 90deg lossless fast path");

        // 0.1° 微小角度与 137.3° 钝角旋转测试
        const dsp::ImageBuffer rotTiny = rotateArbitrary(solid, 0.1, true, dsp::BorderMode::Zero);
        const std::uint8_t *tinyCenter = rotTiny.pixel(rotTiny.width() / 2, rotTiny.height() / 2);
        CHECK(tinyCenter[0] == 180 && tinyCenter[1] == 90 && tinyCenter[2] == 45 && tinyCenter[3] == 255,
              "rotateArbitrary 0.1 deg center");

        const dsp::ImageBuffer rotObtuse = rotateArbitrary(solid, -137.3, true, dsp::BorderMode::Zero);
        const std::uint8_t *obtuseCenter = rotObtuse.pixel(rotObtuse.width() / 2, rotObtuse.height() / 2);
        CHECK(obtuseCenter[0] == 180 && obtuseCenter[1] == 90 && obtuseCenter[2] == 45 && obtuseCenter[3] == 255,
              "rotateArbitrary -137.3 deg center");
    }

    // 6. 双线性缩放与预览缓冲生成测试
    {
        dsp::ImageBuffer hiRes(200, 100);
        hiRes.fill(64, 128, 192, 255);
        const dsp::ImageBuffer preview = makePreviewBuffer(hiRes, 100);
        CHECK(preview.width() == 100 && preview.height() == 50, "makePreviewBuffer aspect & size");
        const std::uint8_t *p = preview.pixel(50, 25);
        CHECK(p[0] == 64 && p[1] == 128 && p[2] == 192 && p[3] == 255, "resizeBilinear uniform color");

        // 小于上限时不缩放
        const dsp::ImageBuffer unchanged = makePreviewBuffer(hiRes, 500);
        CHECK(unchanged.width() == 200 && unchanged.height() == 100, "makePreviewBuffer no upscale");
    }

    // 7. Pipeline 端到端集成测试（旋转 + 翻转 + 归一化裁剪 + computeOutputSize）
    {
        dsp::Pipeline pipe;
        pipe.setSource(src);
        dsp::AdjustParams params;
        params.geometry.quarterTurns = 1; // 4x3 -> 3x4
        params.geometry.cropEnabled = true;
        params.geometry.crop = NormalizedRect{0.0, 0.0, 1.0, 0.5}; // 3x4 裁上半部 -> 3x2
        pipe.setParams(params);

        const dsp::ImageBuffer out = pipe.apply();
        int calcW = 0, calcH = 0;
        computeOutputSize(src.width(), src.height(), params.geometry, calcW, calcH);
        CHECK(out.width() == 3 && out.height() == 2 && calcW == 3 && calcH == 2,
              "Pipeline geometry integration & computeOutputSize");
    }
}

static void testSpatialFilter()
{
    using namespace dsp::filter;

    auto makeTextured = [](int w, int h) {
        dsp::ImageBuffer img(w, h);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                std::uint8_t *p = img.pixel(x, y);
                p[0] = static_cast<std::uint8_t>((x * 37 + y * 53 + x * y * 7) % 256);
                p[1] = static_cast<std::uint8_t>((x * 71 + y * 19 + 40) % 256);
                p[2] = static_cast<std::uint8_t>((x * 13 + y * 89 + (x ^ y) * 11) % 256);
                p[3] = static_cast<std::uint8_t>(100 + ((x + y) * 17) % 156);
            }
        }
        return img;
    };

    auto checkAllEqualAlpha = [](const dsp::ImageBuffer &a, const dsp::ImageBuffer &b) {
        if (a.width() != b.width() || a.height() != b.height()) return false;
        for (int y = 0; y < a.height(); ++y) {
            for (int x = 0; x < a.width(); ++x) {
                if (a.pixel(x, y)[3] != b.pixel(x, y)[3]) return false;
            }
        }
        return true;
    };

    // 1. 一维高斯核：奇数长度、对称性、中心最大、归一化总和为 1
    {
        const auto k = buildGaussianKernel1D(1.5);
        const int expectedLen = 2 * static_cast<int>(std::ceil(3.0 * 1.5)) + 1;
        CHECK(static_cast<int>(k.size()) == expectedLen && (k.size() % 2 == 1),
              "gaussian kernel odd 3-sigma length");
        double sum = 0.0;
        bool sym = true;
        const int mid = static_cast<int>(k.size()) / 2;
        bool peakCenter = true;
        for (std::size_t i = 0; i < k.size(); ++i) {
            sum += k[i];
            if (std::fabs(k[i] - k[k.size() - 1 - i]) > 1e-12) sym = false;
            if (static_cast<int>(i) != mid && k[i] >= k[static_cast<std::size_t>(mid)]) {
                peakCenter = false;
            }
        }
        CHECK(sym, "gaussian kernel symmetric");
        CHECK(peakCenter, "gaussian kernel center peak");
        CHECK(std::fabs(sum - 1.0) < 1e-9, "gaussian kernel normalized sum == 1");
    }

    // 2. 可分离高斯滤波：常量不变性、脉冲对称与能量守恒、与暴力 2D 卷积等价、极小尺寸
    {
        dsp::ImageBuffer solid(12, 10);
        solid.fill(77, 134, 210, 123);
        const dsp::ImageBuffer solidOut = gaussianBlur(solid, 1.8, dsp::BorderMode::Mirror);
        bool solidExact = checkAllEqualAlpha(solid, solidOut);
        for (std::size_t i = 0; solidExact && i < solid.byteCount(); i += 4) {
            if (solidOut.data()[i + 0] != 77 || solidOut.data()[i + 1] != 134 ||
                solidOut.data()[i + 2] != 210) {
                solidExact = false;
            }
        }
        CHECK(solidExact, "gaussianBlur constant invariance & alpha");

        // 中心脉冲响应：对称性验证
        dsp::ImageBuffer impulse(15, 15);
        impulse.fill(0, 0, 0, 255);
        impulse.pixel(7, 7)[0] = 255;
        impulse.pixel(7, 7)[1] = 255;
        impulse.pixel(7, 7)[2] = 255;
        const dsp::ImageBuffer impOut = gaussianBlur(impulse, 1.2, dsp::BorderMode::Zero);
        CHECK(impOut.pixel(7 - 2, 7)[0] == impOut.pixel(7 + 2, 7)[0] &&
                  impOut.pixel(7, 7 - 2)[0] == impOut.pixel(7, 7 + 2)[0] &&
                  impOut.pixel(7 - 1, 7 - 1)[0] == impOut.pixel(7 + 1, 7 + 1)[0],
              "gaussianBlur impulse symmetry");
        CHECK(impOut.pixel(7, 7)[0] > impOut.pixel(8, 7)[0] &&
                  impOut.pixel(8, 7)[0] >= impOut.pixel(9, 7)[0],
              "gaussianBlur impulse radial decay");

        // 与直接 2D 高斯卷积数值比对（容差 <= 1）
        const dsp::ImageBuffer tex = makeTextured(9, 7);
        const double sigma = 1.1;
        const auto k = buildGaussianKernel1D(sigma);
        const int r = static_cast<int>(k.size()) / 2;
        for (dsp::BorderMode mode : {dsp::BorderMode::Mirror, dsp::BorderMode::Clamp}) {
            const dsp::ImageBuffer sep = gaussianBlur(tex, sigma, mode);
            int maxDiff = 0;
            for (int y = 0; y < tex.height(); ++y) {
                for (int x = 0; x < tex.width(); ++x) {
                    for (int c = 0; c < 3; ++c) {
                        double acc = 0.0;
                        for (int dy = -r; dy <= r; ++dy) {
                            const double wy = k[static_cast<std::size_t>(dy + r)];
                            for (int dx = -r; dx <= r; ++dx) {
                                const double wx = k[static_cast<std::size_t>(dx + r)];
                                acc += wx * wy * static_cast<double>(tex.at(x + dx, y + dy, c, mode));
                            }
                        }
                        const int ref = static_cast<int>(dsp::clamp8(acc));
                        const int got = static_cast<int>(sep.pixel(x, y)[c]);
                        maxDiff = std::max(maxDiff, std::abs(ref - got));
                    }
                }
            }
            CHECK(maxDiff <= 1 && checkAllEqualAlpha(tex, sep),
                  "gaussianBlur matches 2D reference within 1");
        }

        // 极小图像边界测试（radius > width）
        dsp::ImageBuffer tiny1(1, 1);
        tiny1.fill(42, 84, 126, 200);
        const dsp::ImageBuffer tiny1Out = gaussianBlur(tiny1, 3.0, dsp::BorderMode::Mirror);
        CHECK(tiny1Out.pixel(0, 0)[0] == 42 && tiny1Out.pixel(0, 0)[1] == 84 &&
                  tiny1Out.pixel(0, 0)[2] == 126 && tiny1Out.pixel(0, 0)[3] == 200,
              "gaussianBlur 1x1 sigma=3.0");

        const dsp::ImageBuffer tiny2 = makeTextured(2, 2);
        const dsp::ImageBuffer tiny2Out = gaussianBlur(tiny2, 3.0, dsp::BorderMode::Mirror);
        CHECK(checkAllEqualAlpha(tiny2, tiny2Out), "gaussianBlur 2x2 sigma=3.0 alpha");
    }

    // 3. 可分离滑窗均值滤波：常量不变性、与暴力 2D 均值卷积逐比特精确一致、窄图边界
    {
        dsp::ImageBuffer solid(11, 9);
        solid.fill(33, 145, 222, 180);
        const dsp::ImageBuffer solidOut = boxBlur(solid, 3, dsp::BorderMode::Mirror);
        bool solidExact = checkAllEqualAlpha(solid, solidOut);
        for (std::size_t i = 0; solidExact && i < solid.byteCount(); i += 4) {
            if (solidOut.data()[i + 0] != 33 || solidOut.data()[i + 1] != 145 ||
                solidOut.data()[i + 2] != 222) {
                solidExact = false;
            }
        }
        CHECK(solidExact, "boxBlur constant invariance & alpha");

        const dsp::ImageBuffer tex = makeTextured(11, 9);
        for (int radius : {1, 3}) {
            const int area = (2 * radius + 1) * (2 * radius + 1);
            for (dsp::BorderMode mode :
                 {dsp::BorderMode::Clamp, dsp::BorderMode::Mirror, dsp::BorderMode::Zero}) {
                const dsp::ImageBuffer got = boxBlur(tex, radius, mode);
                bool exact = checkAllEqualAlpha(tex, got);
                for (int y = 0; exact && y < tex.height(); ++y) {
                    for (int x = 0; exact && x < tex.width(); ++x) {
                        for (int c = 0; c < 3; ++c) {
                            int sum = 0;
                            for (int dy = -radius; dy <= radius; ++dy) {
                                for (int dx = -radius; dx <= radius; ++dx) {
                                    sum += static_cast<int>(tex.at(x + dx, y + dy, c, mode));
                                }
                            }
                            const std::uint8_t ref =
                                dsp::clamp8(static_cast<double>(sum) / static_cast<double>(area));
                            if (got.pixel(x, y)[c] != ref) {
                                exact = false;
                                break;
                            }
                        }
                    }
                }
                CHECK(exact, "boxBlur bit-exact match with 2D reference");
            }
        }

        // 1x5 窄图且 radius=4 > width
        const dsp::ImageBuffer strip = makeTextured(1, 5);
        const dsp::ImageBuffer stripOut = boxBlur(strip, 4, dsp::BorderMode::Mirror);
        bool stripExact = checkAllEqualAlpha(strip, stripOut);
        for (int y = 0; stripExact && y < 5; ++y) {
            for (int c = 0; c < 3; ++c) {
                int sum = 0;
                for (int dy = -4; dy <= 4; ++dy) {
                    for (int dx = -4; dx <= 4; ++dx) {
                        sum += static_cast<int>(strip.at(dx, y + dy, c, dsp::BorderMode::Mirror));
                    }
                }
                if (stripOut.pixel(0, y)[c] != dsp::clamp8(static_cast<double>(sum) / 81.0)) {
                    stripExact = false;
                }
            }
        }
        CHECK(stripExact, "boxBlur 1x5 radius=4 Mirror bit-exact");
    }

    // 4. 拉普拉斯锐化：常量不变性、4/8 邻域数值验证、溢出截断与 Alpha 保留
    {
        dsp::ImageBuffer solid(6, 6);
        solid.fill(120, 90, 60, 170);
        const dsp::ImageBuffer s4 = sharpenLaplacian(solid, 1.0, false);
        const dsp::ImageBuffer s8 = sharpenLaplacian(solid, 1.0, true);
        bool exact = checkAllEqualAlpha(solid, s4) && checkAllEqualAlpha(solid, s8);
        for (std::size_t i = 0; exact && i < solid.byteCount(); i += 4) {
            if (s4.data()[i] != 120 || s8.data()[i] != 120) exact = false;
        }
        CHECK(exact, "sharpenLaplacian constant invariance & alpha");

        // 构造 5x5 局部测试块，中心 (2,2) 值 100，4 邻域 80，对角邻域 60
        dsp::ImageBuffer patch(5, 5);
        patch.fill(50, 50, 50, 210);
        patch.pixel(2, 2)[0] = 100;
        patch.pixel(2, 1)[0] = 80;
        patch.pixel(2, 3)[0] = 80;
        patch.pixel(1, 2)[0] = 80;
        patch.pixel(3, 2)[0] = 80;
        patch.pixel(1, 1)[0] = 60;
        patch.pixel(3, 1)[0] = 60;
        patch.pixel(1, 3)[0] = 60;
        patch.pixel(3, 3)[0] = 60;

        // 4-邻域：lap = 4*80 - 4*100 = -80；strength=0.5 -> 100 - 0.5*(-80) = 140
        const dsp::ImageBuffer l4 = sharpenLaplacian(patch, 0.5, false);
        CHECK(l4.pixel(2, 2)[0] == 140 && l4.pixel(2, 2)[3] == 210,
              "sharpenLaplacian 4-neighbor numeric");

        // 8-邻域：lap = (4*80 + 4*60) - 8*100 = 560 - 800 = -240；strength=0.25 -> 100 + 60 = 160
        const dsp::ImageBuffer l8 = sharpenLaplacian(patch, 0.25, true);
        CHECK(l8.pixel(2, 2)[0] == 160 && l8.pixel(2, 2)[3] == 210,
              "sharpenLaplacian 8-neighbor numeric");

        // 强锐化饱和截断测试（不出现无符号回绕）
        dsp::ImageBuffer sat(5, 5);
        sat.fill(20, 20, 20, 255);
        sat.pixel(2, 2)[0] = 240;
        const dsp::ImageBuffer satOut = sharpenLaplacian(sat, 1.5, true);
        CHECK(satOut.pixel(2, 2)[0] == 255 && satOut.pixel(1, 2)[0] == 0,
              "sharpenLaplacian saturation clamp [0, 255]");
    }

    // 5. USM 锐化：常量不变性、阶跃边缘对比度增强、噪声阈值抑制
    {
        dsp::ImageBuffer solid(12, 10);
        solid.fill(100, 150, 200, 190);
        const dsp::ImageBuffer solidOut = sharpenUSM(solid, 1.5, 1.2, 0);
        bool solidExact = checkAllEqualAlpha(solid, solidOut);
        for (std::size_t i = 0; solidExact && i < solid.byteCount(); i += 4) {
            if (solidOut.data()[i + 0] != 100 || solidOut.data()[i + 1] != 150 ||
                solidOut.data()[i + 2] != 200) {
                solidExact = false;
            }
        }
        CHECK(solidExact, "sharpenUSM constant invariance & alpha");

        // 阶跃边缘（左 80，右 180）
        dsp::ImageBuffer step(24, 8);
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 24; ++x) {
                const std::uint8_t v = (x < 12) ? 80 : 180;
                std::uint8_t *p = step.pixel(x, y);
                p[0] = v;
                p[1] = v;
                p[2] = v;
                p[3] = 220;
            }
        }
        const dsp::ImageBuffer stepOut = sharpenUSM(step, 1.0, 1.5, 0, dsp::BorderMode::Clamp);
        CHECK(stepOut.pixel(11, 4)[0] < 80, "sharpenUSM dark edge drops");
        CHECK(stepOut.pixel(12, 4)[0] > 180, "sharpenUSM bright edge rises");
        CHECK(stepOut.pixel(0, 4)[0] == 80 && stepOut.pixel(23, 4)[0] == 180,
              "sharpenUSM far flat regions unchanged");
        CHECK(checkAllEqualAlpha(step, stepOut), "sharpenUSM preserves alpha");

        // 阈值抑制：平坦区微弱噪点被阈值保护，强边缘正常增强
        dsp::ImageBuffer noisyStep = step.clone();
        noisyStep.pixel(2, 4)[0] = 84; // 仅 +4 的微弱噪点
        const dsp::ImageBuffer thrOut = sharpenUSM(noisyStep, 1.5, 1.5, 12, dsp::BorderMode::Clamp);
        CHECK(thrOut.pixel(2, 4)[0] == 84, "sharpenUSM threshold suppresses small noise");
        CHECK(thrOut.pixel(12, 4)[0] > 180, "sharpenUSM threshold still sharpens strong edge");
    }

    // 6. applyDetail 与 Pipeline 端到端集成测试
    {
        DetailParams identity;
        CHECK(identity.isIdentity(), "DetailParams default is identity");
        identity.smoothMethod = SmoothMethod::Gaussian;
        identity.smoothStrength = 0.0;
        CHECK(identity.isIdentity(), "DetailParams zero smoothStrength is identity");
        identity.smoothStrength = 50.0;
        CHECK(!identity.isIdentity(), "DetailParams active smooth is not identity");

        const dsp::ImageBuffer tex = makeTextured(16, 12);
        dsp::Pipeline pipe;
        pipe.setSource(tex);
        dsp::AdjustParams ap;
        ap.geometry.quarterTurns = 1; // 16x12 -> 12x16
        ap.detail.smoothMethod = SmoothMethod::Box;
        ap.detail.boxRadius = 1;
        ap.detail.smoothStrength = 60.0;
        ap.detail.sharpenMethod = SharpenMethod::USM;
        ap.detail.sharpenAmount = 40.0;
        ap.detail.usmRadius = 1.2;
        ap.detail.usmThreshold = 4;
        pipe.setParams(ap);

        const dsp::ImageBuffer out = pipe.apply();
        CHECK(out.width() == 12 && out.height() == 16, "Pipeline geometry + detail size");
    }
}

static void testWatermark()
{
    using namespace dsp::watermark;

    // 1. 预乘 Alpha 与反预乘往返精度，以及旋转白色印章无黑边伪影
    {
        dsp::ImageBuffer src(3, 1);
        src.pixel(0, 0)[0] = 200; src.pixel(0, 0)[1] = 100; src.pixel(0, 0)[2] = 50; src.pixel(0, 0)[3] = 128;
        src.pixel(1, 0)[0] = 255; src.pixel(1, 0)[1] = 255; src.pixel(1, 0)[2] = 255; src.pixel(1, 0)[3] = 0;
        src.pixel(2, 0)[0] = 10;  src.pixel(2, 0)[1] = 20;  src.pixel(2, 0)[2] = 30;  src.pixel(2, 0)[3] = 255;

        const dsp::ImageBuffer pm = premultiplyAlpha(src);
        CHECK(pm.pixel(0, 0)[0] == 100 && pm.pixel(0, 0)[3] == 128, "premultiply half alpha");
        CHECK(pm.pixel(1, 0)[0] == 0 && pm.pixel(1, 0)[3] == 0, "premultiply zero alpha");
        CHECK(pm.pixel(2, 0)[0] == 10 && pm.pixel(2, 0)[3] == 255, "premultiply opaque");

        const dsp::ImageBuffer unpm = unpremultiplyAlpha(pm);
        CHECK(std::abs(static_cast<int>(unpm.pixel(0, 0)[0]) - 200) <= 2 &&
                  std::abs(static_cast<int>(unpm.pixel(0, 0)[1]) - 100) <= 2 &&
                  unpm.pixel(0, 0)[3] == 128,
              "unpremultiply round-trip");
        CHECK(unpm.pixel(1, 0)[0] == 0 && unpm.pixel(1, 0)[3] == 0, "unpremultiply zero alpha");

        // 白色实心方块 + 透明外圈旋转 30° 后，半透明抗锯齿边缘 RGB 应保持接近 255（无黑边）
        dsp::ImageBuffer whiteStamp(16, 16);
        whiteStamp.fill(0, 0, 0, 0);
        for (int y = 4; y < 12; ++y) {
            for (int x = 4; x < 12; ++x) {
                std::uint8_t *p = whiteStamp.pixel(x, y);
                p[0] = 255; p[1] = 255; p[2] = 255; p[3] = 255;
            }
        }
        const dsp::ImageBuffer rot = rotateStamp(whiteStamp, 30.0);
        bool foundSemiTransparent = false;
        bool noDarkHalo = true;
        for (std::size_t i = 0; i < rot.byteCount(); i += 4) {
            const std::uint8_t a = rot.data()[i + 3];
            if (a > 10 && a < 245) {
                foundSemiTransparent = true;
                if (rot.data()[i + 0] < 245 || rot.data()[i + 1] < 245 || rot.data()[i + 2] < 245) {
                    noDarkHalo = false;
                }
            }
        }
        CHECK(foundSemiTransparent && noDarkHalo, "rotateStamp premultiplied has no dark halo");
    }

    // 2. compositeAlpha：不透明底图、全透明底图、零不透明度、越界裁切
    {
        dsp::ImageBuffer dst(8, 8);
        dst.fill(0, 100, 200, 255);

        dsp::ImageBuffer stamp(4, 4);
        stamp.fill(200, 100, 0, 255);

        // opacity = 0.0 -> 原图不变
        dsp::ImageBuffer zeroOp = dst.clone();
        compositeAlpha(zeroOp, stamp, 2, 2, 0.0);
        CHECK(zeroOp.pixel(2, 2)[0] == 0 && zeroOp.pixel(2, 2)[2] == 200, "compositeAlpha opacity=0");

        // opacity = 0.5 -> (100, 100, 100, 255)
        dsp::ImageBuffer halfOp = dst.clone();
        compositeAlpha(halfOp, stamp, 2, 2, 0.5);
        CHECK(halfOp.pixel(2, 2)[0] == 100 && halfOp.pixel(2, 2)[1] == 100 &&
                  halfOp.pixel(2, 2)[2] == 100 && halfOp.pixel(2, 2)[3] == 255,
              "compositeAlpha opaque dst opacity=0.5");
        CHECK(halfOp.pixel(1, 2)[0] == 0 && halfOp.pixel(6, 2)[0] == 0,
              "compositeAlpha outside stamp untouched");

        // 全透明底图 (0,0,0,0) 上叠加纯白半透明，RGB 必须保持 255（不发黑），Alpha 为 128
        dsp::ImageBuffer transparentDst(6, 6);
        transparentDst.fill(0, 0, 0, 0);
        dsp::ImageBuffer white(2, 2);
        white.fill(255, 255, 255, 255);
        compositeAlpha(transparentDst, white, 2, 2, 0.5);
        CHECK(transparentDst.pixel(2, 2)[0] == 255 && transparentDst.pixel(2, 2)[1] == 255 &&
                  transparentDst.pixel(2, 2)[2] == 255 &&
                  std::abs(static_cast<int>(transparentDst.pixel(2, 2)[3]) - 128) <= 1,
              "compositeAlpha transparent dst Porter-Duff");

        // 负坐标与超右下边界部分越界裁切
        dsp::ImageBuffer clipped = dst.clone();
        compositeAlpha(clipped, stamp, -2, -2, 1.0);
        compositeAlpha(clipped, stamp, 6, 6, 1.0);
        CHECK(clipped.pixel(0, 0)[0] == 200 && clipped.pixel(1, 1)[0] == 200 &&
                  clipped.pixel(2, 2)[0] == 0,
              "compositeAlpha negative offset clip");
        CHECK(clipped.pixel(7, 7)[0] == 200 && clipped.pixel(5, 5)[0] == 0,
              "compositeAlpha bottom-right offset clip");
    }

    // 3. applyTextOverlay：居中定位与旋转叠加
    {
        dsp::ImageBuffer canvas(40, 30);
        canvas.fill(30, 30, 30, 255);
        auto stamp = std::make_shared<dsp::ImageBuffer>(10, 4);
        stamp->fill(255, 0, 0, 255);

        TextOverlayParams tp;
        tp.enabled = true;
        tp.stamp = stamp;
        tp.posX = 0.5;
        tp.posY = 0.5;
        tp.angle = 90.0; // 10x4 -> 4x10
        tp.opacity = 100.0;

        const dsp::ImageBuffer out = applyTextOverlay(canvas, tp);
        // 中心 (20, 15) 应为红色，且竖向延伸（y=11..18）为红、横向远处（x=15）保持灰
        CHECK(out.pixel(20, 15)[0] == 255 && out.pixel(20, 11)[0] == 255 &&
                  out.pixel(15, 15)[0] == 30,
              "applyTextOverlay centered 90deg placement");
    }

    // 4. applyWatermark：单点图标缩放 + 旋转平铺四角覆盖
    {
        dsp::ImageBuffer canvas(120, 100);
        canvas.fill(20, 20, 20, 255);

        auto icon = std::make_shared<dsp::ImageBuffer>(40, 20);
        icon->fill(0, 220, 0, 255);

        // 单点图标缩放模式（targetScale=20% -> 短边100的20%即长边20 -> 20x10）
        WatermarkParams singleWp;
        singleWp.enabled = true;
        singleWp.mode = WatermarkMode::Single;
        singleWp.stamp = icon;
        singleWp.scaleStampToTarget = true;
        singleWp.targetScale = 20.0;
        singleWp.posX = 0.5;
        singleWp.posY = 0.5;
        singleWp.angle = 0.0;
        singleWp.opacity = 50.0;

        const dsp::ImageBuffer singleOut = applyWatermark(canvas, singleWp);
        CHECK(singleOut.pixel(60, 50)[1] > 100 && singleOut.pixel(10, 10)[1] == 20,
              "applyWatermark single scaled icon");

        // 旋转平铺模式（-30°，错位排布，验证四个象限均被覆盖）
        auto tileStamp = std::make_shared<dsp::ImageBuffer>(12, 6);
        tileStamp->fill(255, 255, 255, 255);

        WatermarkParams tiledWp;
        tiledWp.enabled = true;
        tiledWp.mode = WatermarkMode::Tiled;
        tiledWp.stamp = tileStamp;
        tiledWp.angle = -30.0;
        tiledWp.opacity = 40.0;
        tiledWp.spacingX = 80.0;
        tiledWp.spacingY = 80.0;
        tiledWp.stagger = true;

        const dsp::ImageBuffer tiledOut = applyWatermark(canvas, tiledWp);
        auto countModifiedInRegion = [&](int x0, int y0, int x1, int y1) {
            int cnt = 0;
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    if (tiledOut.pixel(x, y)[0] > 20) ++cnt;
                }
            }
            return cnt;
        };
        CHECK(countModifiedInRegion(0, 0, 60, 50) > 20, "tiled watermark covers top-left quadrant");
        CHECK(countModifiedInRegion(60, 0, 120, 50) > 20, "tiled watermark covers top-right quadrant");
        CHECK(countModifiedInRegion(0, 50, 60, 100) > 20, "tiled watermark covers bottom-left quadrant");
        CHECK(countModifiedInRegion(60, 50, 120, 100) > 20, "tiled watermark covers bottom-right quadrant");

        // opacity = 0 时恒等不变
        tiledWp.opacity = 0.0;
        const dsp::ImageBuffer zeroTiled = applyWatermark(canvas, tiledWp);
        CHECK(zeroTiled.pixel(60, 50)[0] == 20 && zeroTiled.pixel(10, 10)[0] == 20,
              "tiled watermark opacity=0 identity");
    }

    // 5. Pipeline 端到端集成（Geometry + Detail + 多文本框叠加顺序 + Watermark）
    {
        dsp::ImageBuffer src(32, 24);
        src.fill(60, 80, 100, 255);

        auto redStamp = std::make_shared<dsp::ImageBuffer>(8, 8);
        redStamp->fill(255, 0, 0, 255);
        auto greenStamp = std::make_shared<dsp::ImageBuffer>(4, 4);
        greenStamp->fill(0, 255, 0, 255);
        auto wmStamp = std::make_shared<dsp::ImageBuffer>(6, 6);
        wmStamp->fill(255, 200, 0, 255);

        dsp::Pipeline pipe;
        pipe.setSource(src);
        dsp::AdjustParams ap;
        ap.geometry.quarterTurns = 1; // 32x24 -> 24x32
        ap.detail.smoothMethod = dsp::filter::SmoothMethod::Box;
        ap.detail.boxRadius = 1;
        ap.detail.smoothStrength = 50.0;

        TextOverlayParams layer1;
        layer1.enabled = true;
        layer1.stamp = redStamp;
        layer1.posX = 0.5;
        layer1.posY = 0.5;
        layer1.opacity = 100.0;

        TextOverlayParams layer2;
        layer2.enabled = true;
        layer2.stamp = greenStamp;
        layer2.posX = 0.5;
        layer2.posY = 0.5;
        layer2.opacity = 100.0;

        ap.textLayers.push_back(layer1);
        ap.textLayers.push_back(layer2);

        ap.watermark.enabled = true;
        ap.watermark.mode = WatermarkMode::Single;
        ap.watermark.stamp = wmStamp;
        ap.watermark.posX = 0.2;
        ap.watermark.posY = 0.2;
        ap.watermark.opacity = 50.0;
        pipe.setParams(ap);

        const dsp::ImageBuffer out = pipe.apply();
        CHECK(out.width() == 24 && out.height() == 32, "Pipeline watermark output size");
        // 中心应由后添加的绿色图层覆盖，外围 (9, 16) 保留先添加的红色图层
        CHECK(out.pixel(12, 16)[1] == 255 && out.pixel(12, 16)[0] == 0,
              "Pipeline multi-text z-order top layer");
        CHECK(out.pixel(9, 16)[0] == 255 && out.pixel(9, 16)[1] == 0,
              "Pipeline multi-text z-order bottom layer");
        CHECK(out.pixel(5, 6)[0] > 100, "Pipeline watermark applied");
    }
}

static void testFaceBeauty()
{
    using namespace dsp::beauty;

    // 1. YCbCr 椭圆肤色概率模型：真实肤色高分，非肤色背景低分
    {
        CHECK(skinProbabilityYCbCr(235, 195, 170) > 0.80, "skinProbability fair East Asian skin");
        CHECK(skinProbabilityYCbCr(195, 145, 115) > 0.80, "skinProbability medium skin");
        CHECK(skinProbabilityYCbCr(145, 100, 75) > 0.75, "skinProbability tanned skin");

        CHECK(skinProbabilityYCbCr(180, 180, 180) < 0.05, "skinProbability neutral gray rejected");
        CHECK(skinProbabilityYCbCr(70, 95, 130) < 0.05, "skinProbability cool blue rejected");
        CHECK(skinProbabilityYCbCr(230, 215, 130) < 0.15, "skinProbability yellow wall rejected");
        CHECK(skinProbabilityYCbCr(210, 40, 45) < 0.15, "skinProbability saturated red rejected");
        CHECK(skinProbabilityYCbCr(25, 20, 18) < 0.05, "skinProbability dark eye/hair rejected");
    }

    // 构造合成人像测试图：带纹理的冷蓝灰背景 + 居中椭圆人脸（含轻微肤质噪点 + 暗色双眼与嘴部）
    auto makePortrait = [](int w, int h) {
        dsp::ImageBuffer img(w, h);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                std::uint8_t *p = img.pixel(x, y);
                // 纹理冷色背景（便于验证背景零改动）
                p[0] = static_cast<std::uint8_t>(60 + ((x * 3 + y * 5) % 25));
                p[1] = static_cast<std::uint8_t>(90 + ((x * 7 + y * 3) % 25));
                p[2] = static_cast<std::uint8_t>(130 + ((x * 5 + y * 7) % 25));
                p[3] = 255;
            }
        }

        const double cx = w * 0.5;
        const double cy = h * 0.48;
        const double rx = w * 0.22;
        const double ry = h * 0.28;

        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const double dx = (x - cx) / rx;
                const double dy = (y - cy) / ry;
                if (dx * dx + dy * dy <= 1.0) {
                    const int noise = (((x * 13 + y * 17) % 15) - 7); // 轻微皮肤纹理噪点
                    std::uint8_t *p = img.pixel(x, y);
                    p[0] = dsp::clamp8(205 + noise);
                    p[1] = dsp::clamp8(158 + noise);
                    p[2] = dsp::clamp8(130 + noise);
                    p[3] = 255;
                }
            }
        }

        // 绘制暗色双眼与嘴部特征（提供真实五官亮度对比）
        auto drawSpot = [&](double sx, double sy, double srX, double srY,
                            std::uint8_t r, std::uint8_t g, std::uint8_t b) {
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const double dx = (x - sx) / srX;
                    const double dy = (y - sy) / srY;
                    if (dx * dx + dy * dy <= 1.0) {
                        std::uint8_t *p = img.pixel(x, y);
                        p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
                    }
                }
            }
        };
        drawSpot(cx - rx * 0.36, cy - ry * 0.16, rx * 0.14, ry * 0.08, 35, 30, 28); // 左眼
        drawSpot(cx + rx * 0.36, cy - ry * 0.16, rx * 0.14, ry * 0.08, 35, 30, 28); // 右眼
        drawSpot(cx, cy + ry * 0.38, rx * 0.24, ry * 0.07, 155, 70, 75);            // 嘴唇
        return img;
    };

    // 2. 纯 C++ Viola-Jones Haar 级联权重加载与抗误检负样本测试
    {
        const bool loaded = loadHaarCascade("assets/haarcascade_frontalface_alt2.xml") ||
                            loadHaarCascade("../assets/haarcascade_frontalface_alt2.xml") ||
                            loadHaarCascade("../../assets/haarcascade_frontalface_alt2.xml");
        CHECK(loaded && isHaarCascadeLoaded(), "loadHaarCascade loads alt2 XML weights");
        CHECK(haarCascadeStageCount() == 20, "haarCascadeStageCount == 20");

        dsp::ImageBuffer pureBg(120, 120);
        pureBg.fill(70, 100, 140, 255);
        CHECK(detectFaces(pureBg).empty(), "detectFaces finds 0 faces on pure blue background");

        // 抗误检负样本 1：高频混沌暖色树叶/网格噪声图 -> 必须 0 误检
        dsp::ImageBuffer foliageNoise(160, 160);
        for (int y = 0; y < 160; ++y) {
            for (int x = 0; x < 160; ++x) {
                std::uint8_t *p = foliageNoise.pixel(x, y);
                const bool brightLeaf = (((x * 7 + y * 13) ^ (x * 3 - y * 5)) & 3) != 0;
                p[0] = brightLeaf ? 200 : 50;
                p[1] = brightLeaf ? 155 : 65;
                p[2] = brightLeaf ? 125 : 40;
                p[3] = 255;
            }
        }
        CHECK(detectFaces(foliageNoise).empty(), "detectFaces rejects chaotic warm foliage/mesh");

        // 抗误检负样本 2：斜向平滑肤色长条/腿部 + 单侧暗带 -> 必须 0 误检
        dsp::ImageBuffer legLike(160, 160);
        legLike.fill(40, 50, 70, 255);
        for (int y = 10; y < 155; ++y) {
            const int cxLeg = 45 + (y * 35) / 160;
            for (int x = cxLeg - 24; x <= cxLeg + 24; ++x) {
                if (x < 0 || x >= 160) continue;
                std::uint8_t *p = legLike.pixel(x, y);
                const bool strap = (y >= 70 && y <= 78 && x > cxLeg - 5);
                p[0] = strap ? 45 : 210;
                p[1] = strap ? 35 : 168;
                p[2] = strap ? 30 : 142;
                p[3] = 255;
            }
        }
        CHECK(detectFaces(legLike).empty(), "detectFaces rejects diagonal skin leg with strap");

        // 抗误检负样本 3：纯平暖米黄墙面 -> 必须 0 误检
        dsp::ImageBuffer beigeWall(140, 140);
        beigeWall.fill(210, 178, 152, 255);
        CHECK(detectFaces(beigeWall).empty(), "detectFaces rejects uniform warm beige wall");

        // 抗误检负样本 4：上暗下亮路面+路沿阴影条纹 -> 必须 0 误检
        dsp::ImageBuffer sidewalk(160, 160);
        for (int y = 0; y < 160; ++y) {
            for (int x = 0; x < 160; ++x) {
                std::uint8_t *p = sidewalk.pixel(x, y);
                if (y < 60) {
                    p[0] = 65; p[1] = 75; p[2] = 60;
                } else if (y > 115 && y < 126) {
                    p[0] = 95; p[1] = 90; p[2] = 85;
                } else {
                    p[0] = 225; p[1] = 205; p[2] = 175;
                }
                p[3] = 255;
            }
        }
        CHECK(detectFaces(sidewalk).empty(), "detectFaces rejects backlit sidewalk with curb shadow");
    }

    // 3. 羽化掩码：中心高权重、暗色眼睛受肤色保护降权、椭圆外严格为 0
    {
        const dsp::ImageBuffer portrait = makePortrait(160, 160);
        const auto mask = buildFaceMaskROI(portrait, 40, 30, 80, 100, true);
        CHECK(mask.size() == 80u * 100u, "buildFaceMaskROI size");
        // 椭圆中心皮肤区域（脸颊/鼻梁）权重高
        const float centerW = mask[50u * 80u + 40u];
        // ROI 四个角（椭圆外）必须严格 0.0f
        const float cornerW = mask[0];
        // 左眼中心相对 ROI 坐标约为 (40 - 13, 47 - 7) = (27, 40)
        const float eyeW = mask[40u * 80u + 27u];
        CHECK(centerW > 0.80f, "buildFaceMaskROI center high weight");
        CHECK(cornerW == 0.0f, "buildFaceMaskROI corner strictly zero");
        CHECK(eyeW < centerW * 0.5f, "buildFaceMaskROI protects dark eye feature");
    }

    // 4. 局部双边滤波保边性验证：平坦区微弱噪点被平滑，强阶跃边缘保持锐利
    {
        dsp::ImageBuffer edgeImg(32, 16);
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 32; ++x) {
                std::uint8_t *p = edgeImg.pixel(x, y);
                const int base = (x < 16) ? 60 : 210;
                const int noise = ((x + y) % 2 == 0) ? 5 : -5;
                const std::uint8_t v = dsp::clamp8(base + noise);
                p[0] = v; p[1] = v; p[2] = v; p[3] = 255;
            }
        }
        std::vector<float> fullMask(32u * 16u, 1.0f);
        const dsp::ImageBuffer bilat = bilateralFilterROI(edgeImg, 0, 0, 32, 16, fullMask, 3, 2.5, 25.0);
        // 平坦区噪点方差显著降低
        const int diffBefore = std::abs(static_cast<int>(edgeImg.pixel(6, 8)[0]) - static_cast<int>(edgeImg.pixel(7, 8)[0]));
        const int diffAfter = std::abs(static_cast<int>(bilat.pixel(6, 8)[0]) - static_cast<int>(bilat.pixel(7, 8)[0]));
        CHECK(diffAfter < diffBefore, "bilateralFilterROI smooths flat-region small noise");
        // 阶跃边缘 (x=15 vs x=16) 仍保持超过 120 的陡峭跃变
        const int edgeGap = std::abs(static_cast<int>(bilat.pixel(16, 8)[0]) - static_cast<int>(bilat.pixel(15, 8)[0]));
        CHECK(edgeGap > 120, "bilateralFilterROI preserves strong step edge");
    }

    // 5. 局部美颜核心约束：人脸内变亮变平滑变红润，人脸框外背景 100% 逐字节零改动
    {
        const dsp::ImageBuffer portrait = makePortrait(160, 160);
        FaceRect fr{0.25, 0.18, 0.50, 0.60, 0.95};
        BeautyParams bp;
        bp.enabled = true;
        bp.skinSmooth = 80.0;
        bp.whitening = 70.0;
        bp.rosy = 60.0;
        bp.useSkinMask = true;
        bp.autoDetectIfEmpty = false;
        bp.faces.push_back(fr);

        const dsp::ImageBuffer out = applyFaceBeauty(portrait, bp);

        // 脸部中心皮肤应明显提亮（美白生效）且更红润
        const std::uint8_t *origCenter = portrait.pixel(80, 80);
        const std::uint8_t *outCenter = out.pixel(80, 80);
        CHECK(outCenter[0] > origCenter[0] + 10 && outCenter[1] > origCenter[1] + 5,
              "applyFaceBeauty brightens and enhances face skin");

        // 严格逐像素检查人脸框外全部背景像素零改动
        const int rx0 = static_cast<int>(std::floor(fr.x * 160));
        const int ry0 = static_cast<int>(std::floor(fr.y * 160));
        const int rx1 = static_cast<int>(std::ceil((fr.x + fr.width) * 160));
        const int ry1 = static_cast<int>(std::ceil((fr.y + fr.height) * 160));
        bool backgroundUntouched = true;
        for (int y = 0; y < 160 && backgroundUntouched; ++y) {
            for (int x = 0; x < 160; ++x) {
                if (x >= rx0 && x < rx1 && y >= ry0 && y < ry1) continue;
                const std::uint8_t *a = portrait.pixel(x, y);
                const std::uint8_t *b = out.pixel(x, y);
                if (a[0] != b[0] || a[1] != b[1] || a[2] != b[2] || a[3] != b[3]) {
                    backgroundUntouched = false;
                    break;
                }
            }
        }
        CHECK(backgroundUntouched, "applyFaceBeauty strictly zero-modification outside face ROI");

        // 6. Pipeline 端到端集成（Geometry + Detail + FaceBeauty + Text + Watermark）
        dsp::Pipeline pipe;
        pipe.setSource(portrait);
        dsp::AdjustParams ap;
        ap.beauty = bp;
        pipe.setParams(ap);
        const dsp::ImageBuffer pipeOut = pipe.apply();
        CHECK(pipeOut.pixel(80, 80)[0] > origCenter[0] + 10 &&
                  pipeOut.pixel(5, 5)[0] == portrait.pixel(5, 5)[0],
              "Pipeline integrates FaceBeauty with untouched background");
    }
}

static bool bytesEqual(const dsp::ImageBuffer &a, const dsp::ImageBuffer &b)
{
    if (a.width() != b.width() || a.height() != b.height()) return false;
    for (std::size_t i = 0; i < a.byteCount(); ++i) {
        if (a.data()[i] != b.data()[i]) return false;
    }
    return true;
}

static void testTone()
{
    using namespace dsp::tone;

    // 1. 曲线 LUT：对角两点恒等（线性与样条均一致）
    {
        const std::vector<CurvePoint> id{{0.0, 0.0}, {1.0, 1.0}};
        const auto lutLin = buildCurveLUT(id, CurveMethod::Linear);
        const auto lutSpl = buildCurveLUT(id, CurveMethod::Spline);
        bool ok = true;
        for (int i = 0; i < 256; ++i) {
            if (lutLin[static_cast<std::size_t>(i)] != i ||
                lutSpl[static_cast<std::size_t>(i)] != i) {
                ok = false;
                break;
            }
        }
        CHECK(ok, "curve LUT identity for diagonal 2-point");
    }

    // 2. 曲线 LUT：分段线性中点提升
    {
        const std::vector<CurvePoint> pts{{0.0, 0.0}, {0.5, 1.0}, {1.0, 1.0}};
        const auto lut = buildCurveLUT(pts, CurveMethod::Linear);
        CHECK(lut[64] == 128, "linear curve midpoint x=0.25 -> 128");
        CHECK(lut[127] == 255 || lut[128] == 255, "linear curve reaches 255 at x=0.5");
    }

    // 3. 直方图统计：纯色图各通道计数等于像素总数
    {
        dsp::ImageBuffer img(10, 8);
        img.fill(20, 120, 220, 255);
        const Histogram h = computeHistogram(img);
        const std::size_t total = img.pixelCount();
        CHECK(h.r[20] == total && h.g[120] == total && h.b[220] == total,
              "histogram solid color bins == pixelCount");
    }

    // 4. 直方图均衡：低对比度图动态范围被拉伸
    {
        dsp::ImageBuffer img(64, 64);
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 64; ++x) {
                std::uint8_t *p = img.pixel(x, y);
                const std::uint8_t v = static_cast<std::uint8_t>(100 + (x * 40) / 64);
                p[0] = p[1] = p[2] = v;
                p[3] = 255;
            }
        }
        auto range = [](const dsp::ImageBuffer &im) {
            std::uint8_t mn = 255, mx = 0;
            for (std::size_t i = 0; i < im.byteCount(); i += 4) {
                if (im.data()[i] < mn) mn = im.data()[i];
                if (im.data()[i] > mx) mx = im.data()[i];
            }
            return static_cast<int>(mx) - static_cast<int>(mn);
        };
        const int before = range(img);
        const dsp::ImageBuffer eq = equalizeHistogram(img);
        CHECK(range(eq) > before, "equalizeHistogram widens dynamic range");
    }

    // 5. 光影：恒等返回原图、亮度提升黑点、对比度轴心不变
    {
        dsp::ImageBuffer img(8, 8);
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                std::uint8_t *p = img.pixel(x, y);
                p[0] = static_cast<std::uint8_t>(x * 30);
                p[1] = static_cast<std::uint8_t>(y * 30);
                p[2] = static_cast<std::uint8_t>((x + y) * 15);
                p[3] = 255;
            }
        }
        const dsp::ImageBuffer identity = applyTone(img, 0, 0, 0, false, CurvesParams{});
        CHECK(bytesEqual(img, identity), "applyTone identity returns clone");

        dsp::ImageBuffer black(4, 4);
        black.fill(0, 0, 0, 255);
        const dsp::ImageBuffer bright = applyTone(black, 100, 0, 0, false, CurvesParams{});
        CHECK(bright.pixel(0, 0)[0] == 255, "brightness +100 lifts black to 255");

        dsp::ImageBuffer gray(4, 4);
        gray.fill(128, 128, 128, 255);
        const dsp::ImageBuffer contrasted = applyTone(gray, 0, 0, 60, false, CurvesParams{});
        CHECK(contrasted.pixel(0, 0)[0] == 128, "contrast keeps pivot 128 unchanged");
    }
}

static void testColor()
{
    using namespace dsp::coloradjust;

    dsp::ImageBuffer img(4, 4);
    img.fill(200, 100, 50, 255);

    // 1. 恒等
    {
        const dsp::ImageBuffer out = applyColor(img, ColorParams{});
        CHECK(bytesEqual(img, out), "applyColor identity returns clone");
    }

    // 2. 全局饱和度 -100 -> 灰度
    {
        ColorParams p;
        p.saturation = -100.0;
        const dsp::ImageBuffer out = applyColor(img, p);
        const std::uint8_t *px = out.pixel(1, 1);
        CHECK(px[0] == px[1] && px[1] == px[2], "saturation -100 produces grayscale");
    }

    // 3. 色温变暖：R 增 B 减
    {
        ColorParams p;
        p.temperature = 100.0;
        const dsp::ImageBuffer out = applyColor(img, p);
        CHECK(out.pixel(1, 1)[0] > 200 && out.pixel(1, 1)[2] < 50,
              "temperature warm raises R lowers B");
    }

    // 4. HSL 分色：仅红色区去饱和 -> 红像素变灰
    {
        dsp::ImageBuffer red(4, 4);
        red.fill(255, 0, 0, 255);
        ColorParams p;
        p.hsl[0].saturation = -100.0;
        const dsp::ImageBuffer out = applyColor(red, p);
        const std::uint8_t *px = out.pixel(1, 1);
        CHECK(px[0] == px[1] && px[1] == px[2], "HSL red-range desaturation turns red gray");
    }
}

static void testDehaze()
{
    // 1. strength 0 -> 原图
    {
        dsp::ImageBuffer img(16, 16);
        img.fill(120, 150, 180, 255);
        const dsp::ImageBuffer out = dsp::dehaze::applyDehaze(img, 0.0);
        CHECK(bytesEqual(img, out), "dehaze strength 0 returns clone");
    }

    // 2. 均匀雾图基本不变
    {
        dsp::ImageBuffer img(32, 32);
        img.fill(200, 200, 200, 255);
        const dsp::ImageBuffer out = dsp::dehaze::applyDehaze(img, 100.0);
        const std::uint8_t *px = out.pixel(16, 16);
        CHECK(std::abs(static_cast<int>(px[0]) - 200) <= 2, "dehaze uniform haze unchanged");
    }

    // 3. 合成低对比度雾图去雾后对比度提升
    {
        dsp::ImageBuffer img(48, 48);
        for (int y = 0; y < 48; ++y) {
            for (int x = 0; x < 48; ++x) {
                std::uint8_t *p = img.pixel(x, y);
                const double orig = ((x / 12 + y / 12) % 2 == 0) ? 255.0 : 0.0;
                const double hazy = orig * 0.3 + 220.0 * 0.7; // I = orig*t + A*(1-t)
                p[0] = p[1] = p[2] = static_cast<std::uint8_t>(std::lround(hazy));
                p[3] = 255;
            }
        }
        auto range = [](const dsp::ImageBuffer &im) {
            std::uint8_t mn = 255, mx = 0;
            for (std::size_t i = 0; i < im.byteCount(); i += 4) {
                const std::uint8_t yv = static_cast<std::uint8_t>(std::lround(
                    0.299 * im.data()[i] + 0.587 * im.data()[i + 1] + 0.114 * im.data()[i + 2]));
                if (yv < mn) mn = yv;
                if (yv > mx) mx = yv;
            }
            return static_cast<int>(mx) - static_cast<int>(mn);
        };
        const int before = range(img);
        const dsp::ImageBuffer out = dsp::dehaze::applyDehaze(img, 100.0);
        CHECK(range(out) > before, "dehaze increases contrast of hazy checkerboard");
    }
}

int main()
{
    testImageBuffer();
    testColorSpace();
    testGeometry();
    testSpatialFilter();
    testTone();
    testColor();
    testDehaze();
    testWatermark();
    testFaceBeauty();
    if (g_failures == 0) {
        std::printf("ALL TESTS PASSED\n");
        return 0;
    }
    std::printf("%d TEST(S) FAILED\n", g_failures);
    return 1;
}

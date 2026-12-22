#include "core/ColorSpace.h"
#include "core/ImageBuffer.h"
#include "core/Pipeline.h"
#include "core/basic/Geometry.h"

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

int main()
{
    testImageBuffer();
    testColorSpace();
    testGeometry();
    if (g_failures == 0) {
        std::printf("ALL TESTS PASSED\n");
        return 0;
    }
    std::printf("%d TEST(S) FAILED\n", g_failures);
    return 1;
}

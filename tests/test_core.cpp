// ============================================================================
//  test_core.cpp —— core 层最小单元测试（暂无外部依赖的简易断言框架）
//
//  说明：脚手架阶段仅验证 ImageBuffer 与色彩空间往返转换；后续每个算法模块
//  完成后请在此补充对应测试用例。
// ============================================================================
#include "core/ColorSpace.h"
#include "core/ImageBuffer.h"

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
    CHECK(buf.width() == 4 && buf.height() == 3, "尺寸");
    CHECK(buf.byteCount() == 4u * 3u * 4u, "字节数");
    buf.fill(10, 20, 30, 255);
    const std::uint8_t *p = buf.pixel(2, 1);
    CHECK(p[0] == 10 && p[1] == 20 && p[2] == 30 && p[3] == 255, "填充值");

    CHECK(dsp::sampleIndex(-1, 5, dsp::BorderMode::Clamp) == 0, "Clamp 左边界");
    CHECK(dsp::sampleIndex(5, 5, dsp::BorderMode::Clamp) == 4, "Clamp 右边界");
    CHECK(dsp::sampleIndex(-1, 5, dsp::BorderMode::Mirror) == 1, "Mirror 左边界");
    CHECK(dsp::sampleIndex(5, 5, dsp::BorderMode::Mirror) == 3, "Mirror 右边界");
    CHECK(dsp::sampleIndex(-1, 5, dsp::BorderMode::Zero) == -1, "Zero 模式");
}

static void testColorSpace()
{
    // RGB <-> HSL 往返
    const double eps = 1e-6;
    for (int i = 0; i < 20; ++i) {
        const double r = i / 19.0, g = 1.0 - r, b = 0.5 * r;
        const dsp::color::HSL hsl = dsp::color::rgbToHsl(r, g, b);
        double rr, gg, bb;
        dsp::color::hslToRgb(hsl, rr, gg, bb);
        CHECK(std::fabs(rr - r) < eps && std::fabs(gg - g) < eps && std::fabs(bb - b) < eps,
              "RGB->HSL->RGB 往返");
    }
    // RGB <-> HSV 往返
    {
        double r, g, b;
        const dsp::color::HSV hsv{120.0, 0.5, 0.8};
        dsp::color::hsvToRgb(hsv, r, g, b);
        const dsp::color::HSV back = dsp::color::rgbToHsv(r, g, b);
        CHECK(std::fabs(back.h - 120.0) < 1e-3 && std::fabs(back.s - 0.5) < 1e-3 &&
                  std::fabs(back.v - 0.8) < 1e-3,
              "HSV 往返");
    }
    // RGB <-> YCbCr 往返（允许 ±1 舍入误差）
    for (int i = 0; i < 256; i += 15) {
        const std::uint8_t r = static_cast<std::uint8_t>(i);
        const std::uint8_t g = static_cast<std::uint8_t>(255 - i);
        const std::uint8_t b = static_cast<std::uint8_t>(i / 2);
        const dsp::color::YCbCr c = dsp::color::rgbToYCbCr(r, g, b);
        std::uint8_t rr, gg, bb;
        dsp::color::yCbCrToRgb(c, rr, gg, bb);
        CHECK(std::abs(rr - r) <= 1 && std::abs(gg - g) <= 1 && std::abs(bb - b) <= 1,
              "YCbCr 往返");
    }
}

int main()
{
    testImageBuffer();
    testColorSpace();
    if (g_failures == 0) {
        std::printf("ALL TESTS PASSED\n");
        return 0;
    }
    std::printf("%d TEST(S) FAILED\n", g_failures);
    return 1;
}

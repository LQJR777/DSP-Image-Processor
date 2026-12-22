// ============================================================================
//  ColorSpace.cpp —— 自研色彩空间转换实现
// ============================================================================
#include "core/ColorSpace.h"

#include <algorithm>
#include <cmath>

namespace dsp {
namespace color {

namespace {
double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

/// 色相辅助函数：h ∈ [0,360)
double hueFromRgb(double r, double g, double b, double max, double delta)
{
    if (delta <= 1e-12) return 0.0;
    double h;
    if (max == r)
        h = std::fmod((g - b) / delta, 6.0);
    else if (max == g)
        h = (b - r) / delta + 2.0;
    else
        h = (r - g) / delta + 4.0;
    h *= 60.0;
    if (h < 0.0) h += 360.0;
    return h;
}

/// HSL/HSV -> RGB 的公共辅助函数
double hueToChannel(double p, double q, double t)
{
    if (t < 0.0) t += 1.0;
    if (t > 1.0) t -= 1.0;
    if (t < 1.0 / 6.0) return p + (q - p) * 6.0 * t;
    if (t < 1.0 / 2.0) return q;
    if (t < 2.0 / 3.0) return p + (q - p) * (2.0 / 3.0 - t) * 6.0;
    return p;
}
} // namespace

HSL rgbToHsl(double r, double g, double b)
{
    const double max = std::max({r, g, b});
    const double min = std::min({r, g, b});
    const double l = 0.5 * (max + min);
    const double delta = max - min;
    HSL out{0.0, 0.0, l};
    if (delta > 1e-12) {
        out.s = l > 0.5 ? delta / (2.0 - max - min) : delta / (max + min);
        out.h = hueFromRgb(r, g, b, max, delta);
    }
    return out;
}

void hslToRgb(const HSL &hsl, double &r, double &g, double &b)
{
    const double h = std::fmod(std::fmod(hsl.h, 360.0) + 360.0, 360.0) / 360.0;
    const double l = clamp01(hsl.l);
    const double s = clamp01(hsl.s);
    if (s <= 1e-12) {
        r = g = b = l;
        return;
    }
    const double q = l < 0.5 ? l * (1.0 + s) : l + s - l * s;
    const double p = 2.0 * l - q;
    r = hueToChannel(p, q, h + 1.0 / 3.0);
    g = hueToChannel(p, q, h);
    b = hueToChannel(p, q, h - 1.0 / 3.0);
}

HSV rgbToHsv(double r, double g, double b)
{
    const double max = std::max({r, g, b});
    const double min = std::min({r, g, b});
    const double delta = max - min;
    HSV out{0.0, max > 1e-12 ? delta / max : 0.0, max};
    out.h = hueFromRgb(r, g, b, max, delta);
    return out;
}

void hsvToRgb(const HSV &hsv, double &r, double &g, double &b)
{
    const double h = std::fmod(std::fmod(hsv.h, 360.0) + 360.0, 360.0) / 60.0;
    const double s = clamp01(hsv.s);
    const double v = clamp01(hsv.v);
    const int sector = static_cast<int>(std::floor(h)) % 6;
    const double f = h - std::floor(h);
    const double p = v * (1.0 - s);
    const double q = v * (1.0 - s * f);
    const double t = v * (1.0 - s * (1.0 - f));
    switch (sector) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
    }
}

YCbCr rgbToYCbCr(std::uint8_t r, std::uint8_t g, std::uint8_t b)
{
    const double rr = r, gg = g, bb = b;
    YCbCr c;
    c.y = 0.299 * rr + 0.587 * gg + 0.114 * bb;
    c.cb = 128.0 + (bb - c.y) * 0.564;
    c.cr = 128.0 + (rr - c.y) * 0.713;
    return c;
}

void yCbCrToRgb(const YCbCr &c, std::uint8_t &r, std::uint8_t &g, std::uint8_t &b)
{
    const double cb = c.cb - 128.0;
    const double cr = c.cr - 128.0;
    const double rr = c.y + 1.402 * cr;
    const double gg = c.y - 0.344136 * cb - 0.714136 * cr;
    const double bb = c.y + 1.772 * cb;
    r = static_cast<std::uint8_t>(std::clamp(rr + 0.5, 0.0, 255.0));
    g = static_cast<std::uint8_t>(std::clamp(gg + 0.5, 0.0, 255.0));
    b = static_cast<std::uint8_t>(std::clamp(bb + 0.5, 0.0, 255.0));
}

} // namespace color
} // namespace dsp

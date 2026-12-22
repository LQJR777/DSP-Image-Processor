#pragma once

#include <cmath>
#include <cstdint>

namespace dsp {
namespace color {

// h: [0, 360), s/l/v: [0, 1]
struct HSL { double h; double s; double l; };
struct HSV { double h; double s; double v; };
// BT.601 full-range, [0, 255]
struct YCbCr { double y; double cb; double cr; };

// RGB 分量范围 [0, 1]
HSL rgbToHsl(double r, double g, double b);
void hslToRgb(const HSL &hsl, double &r, double &g, double &b);

HSV rgbToHsv(double r, double g, double b);
void hsvToRgb(const HSV &hsv, double &r, double &g, double &b);

YCbCr rgbToYCbCr(std::uint8_t r, std::uint8_t g, std::uint8_t b);
void yCbCrToRgb(const YCbCr &c, std::uint8_t &r, std::uint8_t &g, std::uint8_t &b);

} // namespace color
} // namespace dsp

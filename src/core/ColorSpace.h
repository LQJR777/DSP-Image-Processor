// ============================================================================
//  ColorSpace.h —— 自研色彩空间转换（纯标准 C++）
//
//  已实现：RGB <-> HSL、RGB <-> HSV、RGB <-> YCbCr (BT.601 full range)
//  待实现：RGB <-> Lab 等（由负责成员补充）
// ============================================================================
#pragma once

#include <cmath>
#include <cstdint>

namespace dsp {
namespace color {

struct HSL { double h; double s; double l; }; ///< h: [0,360)，s/l: [0,1]
struct HSV { double h; double s; double v; }; ///< h: [0,360)，s/v: [0,1]
struct YCbCr { double y; double cb; double cr; }; ///< y/cb/cr: [0,255]

// ---- RGB 输入为标准化的 [0,1] 浮点；输出同样为 [0,1] ----
HSL rgbToHsl(double r, double g, double b);
void hslToRgb(const HSL &hsl, double &r, double &g, double &b);

HSV rgbToHsv(double r, double g, double b);
void hsvToRgb(const HSV &hsv, double &r, double &g, double &b);

// ---- YCbCr（BT.601，8bit 全范围）----
YCbCr rgbToYCbCr(std::uint8_t r, std::uint8_t g, std::uint8_t b);
void yCbCrToRgb(const YCbCr &c, std::uint8_t &r, std::uint8_t &g, std::uint8_t &b);

} // namespace color
} // namespace dsp

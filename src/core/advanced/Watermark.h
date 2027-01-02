#pragma once

#include "core/ImageBuffer.h"

#include <memory>
#include <vector>

namespace dsp {
namespace watermark {

// 文字工具叠加参数（非破坏性管线使用）
struct TextOverlayParams {
    bool enabled = false;
    std::shared_ptr<const ImageBuffer> stamp; // 栅格化后的文字 RGBA 位图（直通 Alpha）
    double posX = 0.5;                        // 中心归一化 X 坐标 [0.0, 1.0]
    double posY = 0.5;                        // 中心归一化 Y 坐标 [0.0, 1.0]
    double angle = 0.0;                       // 顺时针旋转角度 [-180.0, 180.0]（度）
    double opacity = 100.0;                   // 全局不透明度 [0.0, 100.0]（%）

    bool isActive() const noexcept;
};

// 可见水印排布模式
enum class WatermarkMode {
    Single = 0, // 单点自由定位
    Tiled = 1   // 旋转平铺防伪
};

// 可见水印参数（支持文字水印与图标水印）
struct WatermarkParams {
    bool enabled = false;
    WatermarkMode mode = WatermarkMode::Tiled;
    std::shared_ptr<const ImageBuffer> stamp; // 水印源图像（直通 Alpha RGBA）
    bool scaleStampToTarget = false;          // true 时按 targetScale 缩放印章（图标水印）
    double targetScale = 18.0;                // 图标长边占画布短边百分比 [5.0, 60.0]（%）
    double posX = 0.85;                       // 单点模式中心归一化 X 坐标 [0.0, 1.0]
    double posY = 0.88;                       // 单点模式中心归一化 Y 坐标 [0.0, 1.0]
    double angle = -30.0;                     // 顺时针旋转角度 [-180.0, 180.0]（度）
    double opacity = 35.0;                    // 全局不透明度 [0.0, 100.0]（%）
    double spacingX = 120.0;                  // 平铺水平间距（相对画布短边千分比，[0, 600]）
    double spacingY = 120.0;                  // 平铺垂直间距（相对画布短边千分比，[0, 600]）
    bool stagger = true;                      // 奇偶行半周期错位（防伪砖墙排布）

    bool isActive() const noexcept;
};

// 将直通 Alpha RGBA 缓冲转换为预乘 Alpha（用于缩放/旋转插值前消除透明边缘黑边伪影）
ImageBuffer premultiplyAlpha(const ImageBuffer &src);

// 将预乘 Alpha RGBA 缓冲还原为直通 Alpha
ImageBuffer unpremultiplyAlpha(const ImageBuffer &src);

// 预乘 Alpha 保护的双线性插值印章缩放
ImageBuffer resizeStamp(const ImageBuffer &stamp, int dstWidth, int dstHeight);

// 预乘 Alpha 保护的印章旋转（0°/±90°/±180° 走无损路径，其余角度走反向映射双线性插值）
ImageBuffer rotateStamp(const ImageBuffer &stamp, double angleDegrees);

// Porter-Duff Source-Over 像素级 Alpha 混合（自动裁切越界区域，支持透明目标画布）
void compositeAlpha(ImageBuffer &dst,
                    const ImageBuffer &src,
                    int dstX,
                    int dstY,
                    double opacity = 1.0);

// 原地叠加文字图层
void applyTextOverlayInPlace(ImageBuffer &canvas, const TextOverlayParams &params);

// 非破坏性叠加文字图层
ImageBuffer applyTextOverlay(const ImageBuffer &src, const TextOverlayParams &params);

// 原地按顺序叠加多个文字图层（后添加图层覆盖于先添加图层之上）
void applyTextOverlaysInPlace(ImageBuffer &canvas, const std::vector<TextOverlayParams> &layers);

// 非破坏性叠加多个文字图层
ImageBuffer applyTextOverlays(const ImageBuffer &src, const std::vector<TextOverlayParams> &layers);

// 原地叠加可见水印（单点定位 / 旋转正交晶格平铺）
void applyWatermarkInPlace(ImageBuffer &canvas, const WatermarkParams &params);

// 非破坏性叠加可见水印
ImageBuffer applyWatermark(const ImageBuffer &src, const WatermarkParams &params);

} // namespace watermark
} // namespace dsp

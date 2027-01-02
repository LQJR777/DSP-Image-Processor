#pragma once

#include "core/ImageBuffer.h"

namespace dsp {
namespace geometry {

// 整数像素坐标系下的矩形裁剪区域（左上角为原点，x 向右、y 向下）
struct CropRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

// 归一化矩形区域，各分量取值范围为 [0.0, 1.0]
struct NormalizedRect {
    double x = 0.0;
    double y = 0.0;
    double width = 1.0;
    double height = 1.0;

    bool isFull() const noexcept;
};

// 构图与几何变换参数（非破坏性管线使用）
struct GeometryParams {
    int quarterTurns = 0;              // 90° 整数倍顺时针旋转次数（规范化到 0/1/2/3）
    bool flipHorizontal = false;       // 水平翻转（左右镜像）
    bool flipVertical = false;         // 垂直翻转（上下镜像）
    double freeAngle = 0.0;            // 任意角度顺时针旋转（单位：度，推荐 [-180, 180]）
    bool expandCanvas = true;          // 任意角度旋转时是否扩展为外接画布
    bool autoCropAfterRotate = false;  // 旋转后自动裁切至同比例最大无黑边内接矩形
    bool cropEnabled = false;          // 是否应用下方归一化裁剪框
    NormalizedRect crop{0.0, 0.0, 1.0, 1.0};

    bool isIdentity() const noexcept;
};

// 将归一化裁剪框映射到具体图像像素坐标，并保证边界合法且宽高至少为 1
CropRect toPixelRect(const NormalizedRect &norm, int imageWidth, int imageHeight) noexcept;

// 根据目标宽高比（width / height）在图像中央计算最大内接裁剪区域；
// 若 aspectRatio <= 0，则返回整幅图像区域。
CropRect fitAspectRatio(int imageWidth, int imageHeight, double aspectRatio) noexcept;

// 计算旋转后图像中心与原图同宽高比的最大无黑边内接矩形
CropRect maxInscribedRectAfterRotation(int srcWidth, int srcHeight,
                                       int rotatedWidth, int rotatedHeight,
                                       double angleDegrees) noexcept;

// 矩形 ROI 像素裁剪（逐行拷贝，越界部分自动与原图求交截断）
ImageBuffer crop(const ImageBuffer &src, const CropRect &rect);

// 基于归一化坐标 [0, 1] 的矩形 ROI 裁剪
ImageBuffer cropNormalized(const ImageBuffer &src, const NormalizedRect &norm);

// 水平翻转（左右镜像）与垂直翻转（上下镜像）
ImageBuffer flipHorizontal(const ImageBuffer &src);
ImageBuffer flipVertical(const ImageBuffer &src);

// 90° 整数倍无损旋转（正数顺时针，负数逆时针）
ImageBuffer rotate90(const ImageBuffer &src, int quarterTurns);

// 浮点坐标双线性插值采样（4 通道 RGBA 同时插值）
void sampleBilinear(const ImageBuffer &src, double sx, double sy,
                    BorderMode borderMode, std::uint8_t outRgba[4]) noexcept;

// 双线性插值图像缩放（像素中心对齐映射）
ImageBuffer resizeBilinear(const ImageBuffer &src, int dstWidth, int dstHeight);

// 生成预览分辨率缓冲（保持宽高比，将长边限制在 maxLongEdge 以内）
ImageBuffer makePreviewBuffer(const ImageBuffer &src, int maxLongEdge);

// 任意角度旋转（反向映射 + 双线性插值，角度以顺时针为正，单位：度）
ImageBuffer rotateArbitrary(const ImageBuffer &src, double angleDegrees,
                            bool expandCanvas = true,
                            BorderMode borderMode = BorderMode::Zero);

// 计算经过旋转/翻转（裁剪前）的图像输出尺寸，供 UI 裁剪框计算真实像素比例
void computePreCropSize(int srcWidth, int srcHeight,
                        const GeometryParams &params,
                        int &outWidth, int &outHeight) noexcept;

// 计算完整几何变换（含可选裁剪）后的最终输出像素尺寸
void computeOutputSize(int srcWidth, int srcHeight,
                       const GeometryParams &params,
                       int &outWidth, int &outHeight) noexcept;

// 按标准构图顺序执行几何变换：
// 90° 旋转 -> 镜像翻转 -> 任意角度双线性旋转（及可选自动去黑边）-> ROI 裁剪
ImageBuffer applyGeometry(const ImageBuffer &src, const GeometryParams &params);

} // namespace geometry
} // namespace dsp

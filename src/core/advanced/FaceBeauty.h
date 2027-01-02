#pragma once

#include "core/ImageBuffer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dsp {
namespace beauty {

// 检测到的人脸区域（归一化 [0, 1] 坐标，预览/全分辨率导出/界面叠加通用）
struct FaceRect {
    double x = 0.0;          // 归一化左上角 X
    double y = 0.0;          // 归一化左上角 Y
    double width = 0.0;      // 归一化宽度
    double height = 0.0;     // 归一化高度
    double confidence = 0.0; // 检测置信度 [0.0, 1.0]（手动添加区域为 0）
};

// 局部人脸美颜参数（非破坏性管线使用）
struct BeautyParams {
    bool enabled = false;
    double skinSmooth = 0.0;     // 双边滤波保边磨皮强度 [0.0, 100.0]（%）
    double whitening = 0.0;      // 对数曲线自然美白强度 [0.0, 100.0]（%）
    double rosy = 0.0;           // YCbCr Cr 红润度调节 [0.0, 100.0]（%）
    bool useSkinMask = true;     // 叠加肤色软权重，保护眼睛/眉毛/发丝不被模糊或发白
    bool autoDetectIfEmpty = true; // 当 faces 为空时自动检测（桥接层缓存后置 false）
    std::vector<FaceRect> faces; // 人脸区域列表

    bool isActive() const noexcept;
};

// 加载轻量级 Viola-Jones Haar 级联权重文件（纯 C++ 手写解析，零 OpenCV 依赖）
bool loadHaarCascade(const std::string &xmlPath);
bool loadHaarCascadeFromMemory(const char *xmlData, std::size_t length);
bool isHaarCascadeLoaded() noexcept;
int haarCascadeStageCount() noexcept;

// 基于 Hsu (2002) YCbCr 椭圆肤色模型计算单像素软肤色概率 [0.0, 1.0]
double skinProbabilityYCbCr(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept;

// 纯 C++ 人脸区域检测：手写多尺度图像金字塔 + 积分图（SAT/SqSAT）方差归一化
// Viola-Jones 20 级 AdaBoost Haar 级联分类器 + groupRectangles 共识聚类 + 轻度肤色复核
std::vector<FaceRect> detectFaces(const ImageBuffer &src);

// 在单个人脸 ROI 内生成椭圆 + 可选肤色权重 + 可分离高斯羽化掩码（椭圆外严格为 0.0f）
std::vector<float> buildFaceMaskROI(const ImageBuffer &src,
                                    int roiX, int roiY,
                                    int roiW, int roiH,
                                    bool useSkinMask = true);

// 在指定 ROI 内对掩码非零像素执行手写保边双边滤波（空域高斯 × RGB 值域高斯 LUT）
ImageBuffer bilateralFilterROI(const ImageBuffer &src,
                               int roiX, int roiY,
                               int roiW, int roiH,
                               const std::vector<float> &mask,
                               int radius,
                               double sigmaSpace,
                               double sigmaRange);

// 原地执行局部人脸美颜（严格保证人脸掩码外及背景像素零改动，保留 Alpha）
void applyFaceBeautyInPlace(ImageBuffer &canvas, const BeautyParams &params);

// 非破坏性执行局部人脸美颜
ImageBuffer applyFaceBeauty(const ImageBuffer &src, const BeautyParams &params);

} // namespace beauty
} // namespace dsp

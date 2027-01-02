#pragma once

#include "core/ImageBuffer.h"

#include <vector>

namespace dsp {
namespace filter {

// 平滑滤波算法类型
enum class SmoothMethod {
    None = 0,
    Gaussian = 1,
    Box = 2
};

// 锐化增强算法类型
enum class SharpenMethod {
    None = 0,
    USM = 1,
    Laplacian4 = 2,
    Laplacian8 = 3
};

// 空间域细节处理参数（非破坏性管线使用）
struct DetailParams {
    SmoothMethod smoothMethod = SmoothMethod::None;
    double gaussianSigma = 1.5;      // 高斯滤波标准差 σ，范围 [0.1, 10.0]
    int boxRadius = 2;               // 均值滤波半径 r（核宽 2r+1），范围 [1, 20]
    double smoothStrength = 100.0;   // 平滑混合强度，范围 [0.0, 100.0]（%）

    SharpenMethod sharpenMethod = SharpenMethod::None;
    double sharpenAmount = 50.0;     // 锐化强度，范围 [0.0, 100.0]（%）
    double usmRadius = 1.5;          // USM 高斯半径 σ，范围 [0.3, 8.0]
    int usmThreshold = 0;            // USM 噪声阈值 T，范围 [0, 64]

    BorderMode borderMode = BorderMode::Mirror; // 卷积边界填充策略

    bool isIdentity() const noexcept;
};

// 生成归一化的一维高斯卷积核（radius <= 0 时按 3σ 准则自动取 ceil(3*sigma)）
std::vector<double> buildGaussianKernel1D(double sigma, int radius = 0);

// 可分离高斯滤波（仅处理 RGB，原样保留 Alpha）
ImageBuffer gaussianBlur(const ImageBuffer &src, double sigma,
                         BorderMode borderMode = BorderMode::Mirror);

// 可分离滑动窗口均值滤波（仅处理 RGB，原样保留 Alpha）
ImageBuffer boxBlur(const ImageBuffer &src, int radius,
                    BorderMode borderMode = BorderMode::Mirror);

// 拉普拉斯二阶微分锐化（支持 4 邻域 / 8 邻域，仅处理 RGB，保留 Alpha）
ImageBuffer sharpenLaplacian(const ImageBuffer &src, double strength,
                             bool use8Neighbor = false,
                             BorderMode borderMode = BorderMode::Mirror);

// 非锐化掩模 USM 锐化（浮点高斯低通 + 阈值抑制平坦区噪声，仅处理 RGB，保留 Alpha）
ImageBuffer sharpenUSM(const ImageBuffer &src, double amount, double sigma,
                       int threshold = 0,
                       BorderMode borderMode = BorderMode::Mirror);

// 按“先平滑降噪、后锐化增强”顺序执行完整空间域细节处理
ImageBuffer applyDetail(const ImageBuffer &src, const DetailParams &params);

} // namespace filter
} // namespace dsp

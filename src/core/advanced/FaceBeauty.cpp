#include "core/advanced/FaceBeauty.h"

#include "core/ColorSpace.h"
#include "core/basic/Geometry.h"
#include "core/basic/SpatialFilter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace dsp {
namespace beauty {

namespace {

constexpr double kEps = 1e-6;
constexpr int kDetectMaxLongEdge = 360;
constexpr int kMaxDetectedFaces = 8;

// ============================================================================
// 纯 C++ Viola-Jones Haar 级联数据结构与轻量 XML 解析器（零第三方库依赖）
// ============================================================================

struct HaarRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    double weight = 0.0;
};

struct HaarFeature {
    int rectCount = 0;
    HaarRect rects[3];
};

struct DTreeNode {
    int left = 0;
    int right = 0;
    int featureIdx = 0;
    double threshold = 0.0;
};

struct WeakClassifier {
    int nodeCount = 0;
    DTreeNode nodes[3];
    int leafCount = 0;
    double leaves[4];
};

struct CascadeStage {
    double stageThreshold = 0.0;
    std::vector<WeakClassifier> classifiers;
};

struct HaarCascadeModel {
    int origWidth = 20;
    int origHeight = 20;
    std::vector<CascadeStage> stages;
    std::vector<HaarFeature> features;

    bool valid() const noexcept
    {
        return origWidth > 0 && origHeight > 0 && !stages.empty() && !features.empty();
    }
};

std::mutex g_cascadeMutex;
std::shared_ptr<const HaarCascadeModel> g_cascadeModel;

// 提取一对 XML 标签之间的内容（从 searchPos 起查找）
bool extractTagContent(const std::string &xml,
                       const std::string &openTag,
                       const std::string &closeTag,
                       std::size_t searchPos,
                       std::string &outContent,
                       std::size_t &outNextPos)
{
    const std::size_t start = xml.find(openTag, searchPos);
    if (start == std::string::npos) return false;
    const std::size_t bodyStart = start + openTag.size();
    const std::size_t end = xml.find(closeTag, bodyStart);
    if (end == std::string::npos) return false;
    outContent = xml.substr(bodyStart, end - bodyStart);
    outNextPos = end + closeTag.size();
    return true;
}

// 查找匹配的闭合标签（支持嵌套同名 <_> ... </_> 标签）
bool extractBalancedTag(const std::string &xml,
                        const std::string &openTag,
                        const std::string &closeTag,
                        std::size_t searchPos,
                        std::size_t limitPos,
                        std::string &outContent,
                        std::size_t &outNextPos)
{
    const std::size_t start = xml.find(openTag, searchPos);
    if (start == std::string::npos || start >= limitPos) return false;
    const std::size_t bodyStart = start + openTag.size();
    int depth = 1;
    std::size_t pos = bodyStart;

    while (pos < limitPos && depth > 0) {
        const std::size_t nextOpen = xml.find(openTag, pos);
        const std::size_t nextClose = xml.find(closeTag, pos);
        if (nextClose == std::string::npos || nextClose >= limitPos) return false;

        if (nextOpen != std::string::npos && nextOpen < nextClose && nextOpen < limitPos) {
            ++depth;
            pos = nextOpen + openTag.size();
        } else {
            --depth;
            if (depth == 0) {
                outContent = xml.substr(bodyStart, nextClose - bodyStart);
                outNextPos = nextClose + closeTag.size();
                return true;
            }
            pos = nextClose + closeTag.size();
        }
    }
    return false;
}

std::shared_ptr<HaarCascadeModel> parseHaarCascadeXml(const std::string &xml)
{
    auto model = std::make_shared<HaarCascadeModel>();

    std::string tmp;
    std::size_t nextPos = 0;
    if (extractTagContent(xml, "<width>", "</width>", 0, tmp, nextPos)) {
        model->origWidth = std::stoi(tmp);
    }
    if (extractTagContent(xml, "<height>", "</height>", 0, tmp, nextPos)) {
        model->origHeight = std::stoi(tmp);
    }

    // 1. 解析 <stages> ... </stages>
    std::string stagesBody;
    std::size_t stagesEnd = 0;
    if (!extractTagContent(xml, "<stages>", "</stages>", 0, stagesBody, stagesEnd)) {
        return nullptr;
    }

    std::size_t sp = 0;
    std::string stageBlock;
    while (extractBalancedTag(stagesBody, "<_>", "</_>", sp, stagesBody.size(), stageBlock, sp)) {
        CascadeStage stage;
        std::string threshStr;
        std::size_t tp = 0;
        if (!extractTagContent(stageBlock, "<stageThreshold>", "</stageThreshold>", 0, threshStr, tp)) {
            continue;
        }
        stage.stageThreshold = std::stod(threshStr);

        std::string weakBody;
        std::size_t wpEnd = 0;
        if (!extractTagContent(stageBlock, "<weakClassifiers>", "</weakClassifiers>", 0, weakBody, wpEnd)) {
            continue;
        }

        std::size_t wp = 0;
        std::string weakBlock;
        while (extractBalancedTag(weakBody, "<_>", "</_>", wp, weakBody.size(), weakBlock, wp)) {
            WeakClassifier wc;
            std::string nodesStr, leavesStr;
            std::size_t p1 = 0, p2 = 0;
            if (!extractTagContent(weakBlock, "<internalNodes>", "</internalNodes>", 0, nodesStr, p1) ||
                !extractTagContent(weakBlock, "<leafValues>", "</leafValues>", 0, leavesStr, p2)) {
                continue;
            }

            {
                std::istringstream iss(nodesStr);
                int l = 0, r = 0, fidx = 0;
                double thr = 0.0;
                while (iss >> l >> r >> fidx >> thr) {
                    if (wc.nodeCount < 3) {
                        wc.nodes[wc.nodeCount++] = DTreeNode{l, r, fidx, thr};
                    }
                }
            }
            {
                std::istringstream iss(leavesStr);
                double lv = 0.0;
                while (iss >> lv) {
                    if (wc.leafCount < 4) {
                        wc.leaves[wc.leafCount++] = lv;
                    }
                }
            }

            if (wc.nodeCount > 0 && wc.leafCount > 0) {
                stage.classifiers.push_back(wc);
            }
        }

        if (!stage.classifiers.empty()) {
            model->stages.push_back(std::move(stage));
        }
    }

    // 2. 解析 <features> ... </features>
    std::string featuresBody;
    std::size_t featuresEnd = 0;
    if (!extractTagContent(xml, "<features>", "</features>", stagesEnd, featuresBody, featuresEnd)) {
        return nullptr;
    }

    std::size_t fp = 0;
    std::string featBlock;
    while (extractBalancedTag(featuresBody, "<_>", "</_>", fp, featuresBody.size(), featBlock, fp)) {
        std::string rectsBody;
        std::size_t rbEnd = 0;
        if (!extractTagContent(featBlock, "<rects>", "</rects>", 0, rectsBody, rbEnd)) {
            continue;
        }

        HaarFeature feat;
        std::size_t rp = 0;
        std::string rectStr;
        while (extractTagContent(rectsBody, "<_>", "</_>", rp, rectStr, rp)) {
            std::istringstream iss(rectStr);
            HaarRect hr;
            if (iss >> hr.x >> hr.y >> hr.w >> hr.h >> hr.weight) {
                if (feat.rectCount < 3) {
                    feat.rects[feat.rectCount++] = hr;
                }
            }
        }
        model->features.push_back(feat);
    }

    return model->valid() ? model : nullptr;
}

inline double smoothstep01(double t) noexcept
{
    const double c = std::clamp(t, 0.0, 1.0);
    return c * c * (3.0 - 2.0 * c);
}

// O(1) 64 位整数积分图矩形求和：半开区间 [x, x + rw) × [y, y + rh)
inline std::int64_t satRectSum(const std::vector<std::int64_t> &sat, int stride,
                               int x, int y, int rw, int rh) noexcept
{
    const std::size_t r0 = static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
    const std::size_t r1 = static_cast<std::size_t>(y + rh) * static_cast<std::size_t>(stride);
    return sat[r1 + static_cast<std::size_t>(x + rw)]
         - sat[r0 + static_cast<std::size_t>(x + rw)]
         - sat[r1 + static_cast<std::size_t>(x)]
         + sat[r0 + static_cast<std::size_t>(x)];
}

inline std::uint64_t satRectSumU64(const std::vector<std::uint64_t> &sat, int stride,
                                   int x, int y, int rw, int rh) noexcept
{
    const std::size_t r0 = static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
    const std::size_t r1 = static_cast<std::size_t>(y + rh) * static_cast<std::size_t>(stride);
    return sat[r1 + static_cast<std::size_t>(x + rw)]
         - sat[r0 + static_cast<std::size_t>(x + rw)]
         - sat[r1 + static_cast<std::size_t>(x)]
         + sat[r0 + static_cast<std::size_t>(x)];
}

double rectIoU(const FaceRect &a, const FaceRect &b) noexcept
{
    const double x0 = std::max(a.x, b.x);
    const double y0 = std::max(a.y, b.y);
    const double x1 = std::min(a.x + a.width, b.x + b.width);
    const double y1 = std::min(a.y + a.height, b.y + b.height);
    if (x1 <= x0 || y1 <= y0) return 0.0;
    const double inter = (x1 - x0) * (y1 - y0);
    const double areaA = a.width * a.height;
    const double areaB = b.width * b.height;
    const double uni = areaA + areaB - inter;
    return uni > kEps ? (inter / uni) : 0.0;
}

// 计算两个框的包含度：inter / min(areaA, areaB)，用于抑制大脸内部嵌套的小子窗
double rectContainment(const FaceRect &a, const FaceRect &b) noexcept
{
    const double x0 = std::max(a.x, b.x);
    const double y0 = std::max(a.y, b.y);
    const double x1 = std::min(a.x + a.width, b.x + b.width);
    const double y1 = std::min(a.y + a.height, b.y + b.height);
    if (x1 <= x0 || y1 <= y0) return 0.0;
    const double inter = (x1 - x0) * (y1 - y0);
    const double minArea = std::min(a.width * a.height, b.width * b.height);
    return minArea > kEps ? (inter / minArea) : 0.0;
}

// 构建 256 级对数自然美白 LUT：f(v) = ln(1 + (beta - 1) * v) / ln(beta)
void buildWhiteningLut(double strength01, std::uint8_t lut[256]) noexcept
{
    const double s = std::clamp(strength01, 0.0, 1.0);
    if (s <= kEps) {
        for (int i = 0; i < 256; ++i) lut[i] = static_cast<std::uint8_t>(i);
        return;
    }
    const double beta = 1.0 + 3.2 * s;
    const double invLogBeta = 1.0 / std::log(beta);
    for (int i = 0; i < 256; ++i) {
        const double v = static_cast<double>(i) / 255.0;
        const double mapped = std::log(1.0 + (beta - 1.0) * v) * invLogBeta;
        lut[i] = clamp8(mapped * 255.0);
    }
}

} // namespace

bool loadHaarCascadeFromMemory(const char *xmlData, std::size_t length)
{
    if (!xmlData || length == 0) return false;
    std::string xml(xmlData, length);
    auto parsed = parseHaarCascadeXml(xml);
    if (!parsed) return false;

    std::lock_guard<std::mutex> lock(g_cascadeMutex);
    g_cascadeModel = std::move(parsed);
    return true;
}

bool loadHaarCascade(const std::string &xmlPath)
{
    std::ifstream ifs(xmlPath, std::ios::binary);
    if (!ifs.is_open()) return false;
    std::ostringstream oss;
    oss << ifs.rdbuf();
    const std::string content = oss.str();
    return loadHaarCascadeFromMemory(content.data(), content.size());
}

bool isHaarCascadeLoaded() noexcept
{
    std::lock_guard<std::mutex> lock(g_cascadeMutex);
    return g_cascadeModel != nullptr && g_cascadeModel->valid();
}

int haarCascadeStageCount() noexcept
{
    std::lock_guard<std::mutex> lock(g_cascadeMutex);
    return g_cascadeModel ? static_cast<int>(g_cascadeModel->stages.size()) : 0;
}

bool BeautyParams::isActive() const noexcept
{
    return enabled && (skinSmooth > kEps || whitening > kEps || rosy > kEps);
}

// ============================================================================
// 算法名称：YCbCr 椭圆肤色概率模型（Hsu et al. 2002 + RGB 约束）
// 数学公式：
//   1. 由 RGB 转换至 BT.601 YCbCr，提取色度 (Cb, Cr) 与亮度 Y；
//   2. 绕椭圆中心 (109.38, 152.02) 旋转 θ = 2.53 rad：
//        x =  cos(θ)(Cb - 109.38) + sin(θ)(Cr - 152.02)
//        y = -sin(θ)(Cb - 109.38) + cos(θ)(Cr - 152.02)
//      椭圆归一化平方距离：
//        d² = ((x - 1.60) / 25.39)² + ((y - 2.41) / 14.03)²
//   3. 对 d² ∈ [0.85, 1.65] 采用三次 smoothstep 平滑映射至 [1, 0]，
//      并结合 RGB 暖色约束（R > G, R > B）与暗部亮度衰减（Y < 58），
//      有效排除灰白背景、黄墙、大红衣物及黑色眼眉/发丝。
// 边界处理：逐像素独立运算，输出严格钳位在 [0.0, 1.0]。
// 时间复杂度：O(1) / 像素
// ============================================================================
double skinProbabilityYCbCr(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept
{
    // RGB 暖色先验快速剪枝：真实肤色满足 R > G 且 R > B
    if (r <= g || r <= b || r < 45) return 0.0;
    const int maxC = static_cast<int>(r);
    const int minC = static_cast<int>(std::min(g, b));
    const int chromaSpan = maxC - minC;
    if (chromaSpan < 8) return 0.0;

    const color::YCbCr ycc = color::rgbToYCbCr(r, g, b);
    if (ycc.y < 35.0 || ycc.y > 250.0) return 0.0;

    // Hsu (2002) YCbCr 椭圆肤色簇参数
    constexpr double kCx = 109.38;
    constexpr double kCy = 152.02;
    constexpr double kCosT = -0.8186733224819518; // cos(2.53)
    constexpr double kSinT = 0.5742595154251449;  // sin(2.53)
    constexpr double kEcx = 1.60;
    constexpr double kEcy = 2.41;
    constexpr double kInvA = 1.0 / 25.39;
    constexpr double kInvB = 1.0 / 14.03;

    const double dcb = ycc.cb - kCx;
    const double dcr = ycc.cr - kCy;
    const double ex = (kCosT * dcb + kSinT * dcr - kEcx) * kInvA;
    const double ey = (-kSinT * dcb + kCosT * dcr - kEcy) * kInvB;
    const double d2 = ex * ex + ey * ey;
    if (d2 >= 1.65) return 0.0;

    const double ellipProb = (d2 <= 0.85) ? 1.0 : (1.0 - smoothstep01((d2 - 0.85) / 0.80));
    // 低亮度与低色差平滑衰减，保护暗部眼睛、睫毛、眉毛和头发边缘
    const double lumWeight = smoothstep01((ycc.y - 35.0) / 25.0);
    const double spanWeight = smoothstep01((static_cast<double>(chromaSpan) - 8.0) / 10.0);
    const double rgWeight = smoothstep01((static_cast<double>(r) - static_cast<double>(g)) / 10.0);

    return std::clamp(ellipProb * lumWeight * spanWeight * rgWeight, 0.0, 1.0);
}

// ============================================================================
// 算法名称：纯 C++ 手写 Viola-Jones 积分图 + 方差归一化 Haar 级联人脸检测
// 数学原理与实现步骤：
//   1. 图像金字塔：将输入图等比缩放至长边 <= 360px，按 scaleFactor = 1.12 逐级降采样，
//      每层运行原始 20×20 整数坐标 Haar 特征，完全消除分数尺度矩形取整误差；
//   2. 64 位整数积分图（SAT 与 SqSAT）：
//        SAT(x, y)   = Σ_{i<x, j<y} I(i, j)
//        SqSAT(x, y) = Σ_{i<x, j<y} I(i, j)²
//      可在 O(1) 内计算任意矩形灰度均值与方差归一化因子：
//        σ = sqrt(SqSAT(W)/A - (SAT(W)/A)²)，使 Haar 响应对逆光/强弱光照变化保持不变性；
//   3. 20 级 AdaBoost 深度-2 决策树级联：
//      逐特征计算响应 val = Σ_k w_k · SAT(r_k)，与 node.threshold · (σ · A) 比较走左右分支，
//      累加叶节点得分；任一级得分 < stageThreshold 立即剪枝拒绝（约 90% 窗口在前 3 级淘汰）；
//   4. 多尺度 groupRectangles 共识聚类（minNeighbors = 3）+ 彩图轻度肤色复核 + 包含度 NMS，
//      实现极低误检率与精准紧凑人脸框输出。
// 边界处理：未加载权重或图过小时安全返回空列表；所有坐标钳位在 [0, 1]。
// 时间复杂度：O(Σ_levels W_l * H_l * k_avg)，单图约 15~30ms
// ============================================================================
std::vector<FaceRect> detectFaces(const ImageBuffer &src)
{
    std::vector<FaceRect> result;
    if (src.empty() || src.width() < 24 || src.height() < 24) return result;

    std::shared_ptr<const HaarCascadeModel> model;
    {
        std::lock_guard<std::mutex> lock(g_cascadeMutex);
        model = g_cascadeModel;
    }
    if (!model || !model->valid()) return result;

    const int winW = model->origWidth;
    const int winH = model->origHeight;
    const double winArea = static_cast<double>(winW * winH);
    const double invArea = 1.0 / winArea;

    // 顶层工作图像（长边 <= 360px）
    const ImageBuffer baseImg = geometry::makePreviewBuffer(src, kDetectMaxLongEdge);
    const int baseW = baseImg.width();
    const int baseH = baseImg.height();
    if (baseW < winW + 2 || baseH < winH + 2) return result;

    // 判断是否为彩色图（用于最终轻度肤色防误检复核；纯灰度图自动跳过肤色复核）
    double satSum = 0.0;
    int satSamples = 0;
    for (int y = 0; y < baseH; y += 4) {
        const std::uint8_t *row = baseImg.row(y);
        for (int x = 0; x < baseW; x += 4) {
            const std::uint8_t *p = row + static_cast<std::size_t>(x) * 4;
            const int mx = std::max({p[0], p[1], p[2]});
            const int mn = std::min({p[0], p[1], p[2]});
            if (mx > 0) satSum += static_cast<double>(mx - mn) / static_cast<double>(mx);
            ++satSamples;
        }
    }
    const bool isColorImage = (satSamples > 0) && ((satSum / static_cast<double>(satSamples)) >= 0.04);

    // 1. 多尺度图像金字塔扫描
    struct RawBox {
        double x, y, w, h;
    };
    std::vector<RawBox> rawHits;

    constexpr double kScaleFactor = 1.12;
    double scale = 1.0;

    while (true) {
        const int lw = static_cast<int>(std::lround(static_cast<double>(baseW) / scale));
        const int lh = static_cast<int>(std::lround(static_cast<double>(baseH) / scale));
        if (lw < winW + 2 || lh < winH + 2) break;

        const ImageBuffer levelImg = (scale == 1.0)
                                         ? baseImg.clone()
                                         : geometry::resizeBilinear(baseImg, lw, lh);

        // 构建本层 64 位整数积分图 SAT 与平方积分图 SqSAT
        const int stride = lw + 1;
        const std::size_t satSize = static_cast<std::size_t>(stride) * static_cast<std::size_t>(lh + 1);
        std::vector<std::int64_t> sat(satSize, 0);
        std::vector<std::uint64_t> sqSat(satSize, 0);

        for (int y = 0; y < lh; ++y) {
            std::int64_t rowS = 0;
            std::uint64_t rowSq = 0;
            const std::uint8_t *srcRow = levelImg.row(y);
            const std::size_t prevOff = static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
            const std::size_t curOff = static_cast<std::size_t>(y + 1) * static_cast<std::size_t>(stride);

            for (int x = 0; x < lw; ++x) {
                const std::uint8_t *p = srcRow + static_cast<std::size_t>(x) * 4;
                const int gray = static_cast<int>(0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2] + 0.5);
                rowS += gray;
                rowSq += static_cast<std::uint64_t>(gray * gray);
                sat[curOff + static_cast<std::size_t>(x + 1)] = sat[prevOff + static_cast<std::size_t>(x + 1)] + rowS;
                sqSat[curOff + static_cast<std::size_t>(x + 1)] = sqSat[prevOff + static_cast<std::size_t>(x + 1)] + rowSq;
            }
        }

        // 高层大图使用步长 2 提速，中低层使用步长 1 保证召回与定位精度
        const int step = (std::max(lw, lh) >= 240) ? 2 : 1;
        const int maxX = lw - winW;
        const int maxY = lh - winH;

        for (int y = 0; y <= maxY; y += step) {
            for (int x = 0; x <= maxX; x += step) {
                // 方差归一化因子（对逆光与整体亮度偏移完全不变）
                const std::int64_t total = satRectSum(sat, stride, x, y, winW, winH);
                const std::uint64_t sqTotal = satRectSumU64(sqSat, stride, x, y, winW, winH);
                const double mean = static_cast<double>(total) * invArea;
                const double var2 = static_cast<double>(sqTotal) * invArea - mean * mean;
                if (var2 < 16.0) continue; // 跳过极平坦纯色区域

                const double varNorm = std::sqrt(var2);
                const double threshScale = varNorm * winArea;

                // 逐级评估 20 级 AdaBoost 决策树
                bool passed = true;
                for (const CascadeStage &stage : model->stages) {
                    double stageSum = 0.0;
                    for (const WeakClassifier &wc : stage.classifiers) {
                        int nodeIdx = 0;
                        while (true) {
                            const DTreeNode &node = wc.nodes[nodeIdx];
                            const HaarFeature &feat = model->features[static_cast<std::size_t>(node.featureIdx)];
                            double fSum = 0.0;
                            for (int r = 0; r < feat.rectCount; ++r) {
                                const HaarRect &hr = feat.rects[r];
                                fSum += hr.weight * static_cast<double>(
                                    satRectSum(sat, stride, x + hr.x, y + hr.y, hr.w, hr.h));
                            }
                            nodeIdx = (fSum < node.threshold * threshScale) ? node.left : node.right;
                            if (nodeIdx <= 0) {
                                stageSum += wc.leaves[-nodeIdx];
                                break;
                            }
                        }
                    }
                    if (stageSum < stage.stageThreshold) {
                        passed = false;
                        break;
                    }
                }

                if (passed) {
                    rawHits.push_back(RawBox{
                        static_cast<double>(x) / static_cast<double>(lw),
                        static_cast<double>(y) / static_cast<double>(lh),
                        static_cast<double>(winW) / static_cast<double>(lw),
                        static_cast<double>(winH) / static_cast<double>(lh)
                    });
                }
            }
        }

        scale *= kScaleFactor;
    }

    if (rawHits.empty()) return result;

    // 2. 手写等价类聚类（groupRectangles）：按中心与尺寸相对误差 eps = 0.25 聚类
    const std::size_t nHits = rawHits.size();
    std::vector<int> parent(nHits);
    for (std::size_t i = 0; i < nHits; ++i) parent[i] = static_cast<int>(i);

    auto findRoot = [&](int a) {
        while (parent[static_cast<std::size_t>(a)] != a) {
            parent[static_cast<std::size_t>(a)] = parent[static_cast<std::size_t>(parent[static_cast<std::size_t>(a)])];
            a = parent[static_cast<std::size_t>(a)];
        }
        return a;
    };

    auto sameCluster = [](const RawBox &a, const RawBox &b) noexcept {
        constexpr double kEpsGroup = 0.25;
        const double deltaW = kEpsGroup * (std::min(a.w, b.w) + std::max(a.w, b.w)) * 0.5;
        const double deltaH = kEpsGroup * (std::min(a.h, b.h) + std::max(a.h, b.h)) * 0.5;
        return std::fabs(a.x - b.x) <= deltaW &&
               std::fabs(a.y - b.y) <= deltaH &&
               std::fabs((a.x + a.w) - (b.x + b.w)) <= deltaW &&
               std::fabs((a.y + a.h) - (b.y + b.h)) <= deltaH;
    };

    for (std::size_t i = 0; i < nHits; ++i) {
        for (std::size_t j = i + 1; j < nHits; ++j) {
            if (sameCluster(rawHits[i], rawHits[j])) {
                const int ra = findRoot(static_cast<int>(i));
                const int rb = findRoot(static_cast<int>(j));
                if (ra != rb) parent[static_cast<std::size_t>(rb)] = ra;
            }
        }
    }

    struct ClusterAcc {
        double sumX = 0.0, sumY = 0.0, sumW = 0.0, sumH = 0.0;
        int count = 0;
    };
    std::vector<ClusterAcc> acc(nHits);
    for (std::size_t i = 0; i < nHits; ++i) {
        const int r = findRoot(static_cast<int>(i));
        auto &c = acc[static_cast<std::size_t>(r)];
        c.sumX += rawHits[i].x;
        c.sumY += rawHits[i].y;
        c.sumW += rawHits[i].w;
        c.sumH += rawHits[i].h;
        ++c.count;
    }

    // 严格共识门限 minNeighbors = 6（贯彻“宁可漏检、严控误检”原则）
    constexpr int kMinNeighbors = 6;
    std::vector<FaceRect> candidates;

    for (std::size_t i = 0; i < nHits; ++i) {
        if (acc[i].count < kMinNeighbors) continue;
        const double invC = 1.0 / static_cast<double>(acc[i].count);
        double fx = acc[i].sumX * invC;
        double fy = acc[i].sumY * invC;
        double fw = acc[i].sumW * invC;
        double fh = acc[i].sumH * invC;

        // 彩图轻度肤色复核：剔除极少数非肤色纹理误检，同时充分兼容强逆光淡肤色
        if (isColorImage) {
            const int sx0 = std::clamp(static_cast<int>(std::floor((fx + fw * 0.15) * baseW)), 0, baseW - 1);
            const int sy0 = std::clamp(static_cast<int>(std::floor((fy + fh * 0.15) * baseH)), 0, baseH - 1);
            const int sx1 = std::clamp(static_cast<int>(std::ceil((fx + fw * 0.85) * baseW)), sx0 + 1, baseW);
            const int sy1 = std::clamp(static_cast<int>(std::ceil((fy + fh * 0.85) * baseH)), sy0 + 1, baseH);
            double skinSum = 0.0;
            int cnt = 0;
            for (int yy = sy0; yy < sy1; ++yy) {
                const std::uint8_t *row = baseImg.row(yy);
                for (int xx = sx0; xx < sx1; ++xx) {
                    const std::uint8_t *p = row + static_cast<std::size_t>(xx) * 4;
                    skinSum += skinProbabilityYCbCr(p[0], p[1], p[2]);
                    ++cnt;
                }
            }
            const double meanSkin = (cnt > 0) ? (skinSum / static_cast<double>(cnt)) : 0.0;
            if (meanSkin < 0.26) continue;
        }

        // 向下微扩 +6% 高度以完整包住下巴，使椭圆羽化美颜掩码更自然
        fh = std::min(1.0 - fy, fh * 1.06);
        fx = std::clamp(fx, 0.0, 1.0);
        fy = std::clamp(fy, 0.0, 1.0);
        fw = std::clamp(fw, 0.0, 1.0 - fx);

        const double conf = std::clamp(0.65 + 0.34 * (1.0 - std::exp(-static_cast<double>(acc[i].count - 2) / 5.0)),
                                       0.65, 0.99);
        candidates.push_back(FaceRect{fx, fy, fw, fh, conf});
    }

    // 3. 最终 NMS 去重（同时抑制嵌套小子窗）
    std::sort(candidates.begin(), candidates.end(), [](const FaceRect &a, const FaceRect &b) {
        const double rankA = a.confidence * std::pow(std::max(1e-6, a.width * a.height), 0.35);
        const double rankB = b.confidence * std::pow(std::max(1e-6, b.width * b.height), 0.35);
        return rankA > rankB;
    });

    for (const FaceRect &fr : candidates) {
        bool overlapped = false;
        for (const FaceRect &kept : result) {
            if (rectIoU(fr, kept) > 0.30 || rectContainment(fr, kept) > 0.55) {
                overlapped = true;
                break;
            }
        }
        if (!overlapped) {
            result.push_back(fr);
            if (static_cast<int>(result.size()) >= kMaxDetectedFaces) break;
        }
    }

    return result;
}

// ============================================================================
// 算法名称：人脸椭圆与肤色联合权重掩码 + 可分离高斯边缘羽化
// 数学公式：
//   1. 椭圆归一化半径 r = sqrt(((x - cx) / a)² + ((y - cy) / b)²)，
//      其中 a = 0.46 * roiW, b = 0.48 * roiH；
//      r <= 0.72 时 w_e = 1；r ∈ (0.72, 1.0) 三次 smoothstep 衰减；r >= 1.0 时 w_e = 0。
//   2. 若开启 useSkinMask，联合软肤色概率：M_raw = w_e * P_skin(R, G, B)。
//   3. 对 M_raw 执行可分离一维高斯卷积（σ = clamp(0.035 * min(roiW, roiH), 1.5, 12.0)），
//      最后再施加外椭圆硬边界截断（r >= 1.0 严格置 0），确保 ROI 外零渗出。
// 时间复杂度：O(roiW * roiH * (2 * kR + 1))
// ============================================================================
std::vector<float> buildFaceMaskROI(const ImageBuffer &src,
                                    int roiX, int roiY,
                                    int roiW, int roiH,
                                    bool useSkinMask)
{
    std::vector<float> mask;
    if (src.empty() || roiW <= 0 || roiH <= 0) return mask;

    const std::size_t count = static_cast<std::size_t>(roiW) * static_cast<std::size_t>(roiH);
    std::vector<float> raw(count, 0.0f);

    const double ecx = static_cast<double>(roiW - 1) * 0.5;
    const double ecy = static_cast<double>(roiH - 1) * 0.5;
    const double invA = 1.0 / std::max(1.0, static_cast<double>(roiW) * 0.46);
    const double invB = 1.0 / std::max(1.0, static_cast<double>(roiH) * 0.48);

    for (int ly = 0; ly < roiH; ++ly) {
        const int sy = std::clamp(roiY + ly, 0, src.height() - 1);
        const std::uint8_t *srcRow = src.row(sy);
        const double dy = (static_cast<double>(ly) - ecy) * invB;
        const std::size_t rowOff = static_cast<std::size_t>(ly) * static_cast<std::size_t>(roiW);

        for (int lx = 0; lx < roiW; ++lx) {
            const double dx = (static_cast<double>(lx) - ecx) * invA;
            const double r = std::sqrt(dx * dx + dy * dy);
            if (r >= 1.0) continue;

            const double ellipW = (r <= 0.72) ? 1.0 : (1.0 - smoothstep01((r - 0.72) / 0.28));
            double wVal = ellipW;
            if (useSkinMask) {
                const int sx = std::clamp(roiX + lx, 0, src.width() - 1);
                const std::uint8_t *p = srcRow + static_cast<std::size_t>(sx) * 4;
                wVal *= skinProbabilityYCbCr(p[0], p[1], p[2]);
            }
            raw[rowOff + static_cast<std::size_t>(lx)] = static_cast<float>(wVal);
        }
    }

    // 可分离一维高斯羽化
    const double sigma = std::clamp(static_cast<double>(std::min(roiW, roiH)) * 0.035, 1.5, 12.0);
    const std::vector<double> kernelD = filter::buildGaussianKernel1D(sigma);
    const int kSize = static_cast<int>(kernelD.size());
    const int kRadius = kSize / 2;
    std::vector<float> kernel(static_cast<std::size_t>(kSize));
    for (int i = 0; i < kSize; ++i) {
        kernel[static_cast<std::size_t>(i)] = static_cast<float>(kernelD[static_cast<std::size_t>(i)]);
    }

    std::vector<float> temp(count, 0.0f);
    mask.assign(count, 0.0f);

    // 水平卷积（越界按 0 处理，保持边界自然衰减）
    for (int ly = 0; ly < roiH; ++ly) {
        const std::size_t rowOff = static_cast<std::size_t>(ly) * static_cast<std::size_t>(roiW);
        for (int lx = 0; lx < roiW; ++lx) {
            float acc = 0.0f;
            for (int t = -kRadius; t <= kRadius; ++t) {
                const int nx = lx + t;
                if (nx >= 0 && nx < roiW) {
                    acc += kernel[static_cast<std::size_t>(t + kRadius)] *
                           raw[rowOff + static_cast<std::size_t>(nx)];
                }
            }
            temp[rowOff + static_cast<std::size_t>(lx)] = acc;
        }
    }

    // 垂直卷积 + 外椭圆严格截断（保证椭圆外部及 ROI 边缘严格 0.0f）
    for (int ly = 0; ly < roiH; ++ly) {
        const double dy = (static_cast<double>(ly) - ecy) * invB;
        const std::size_t rowOff = static_cast<std::size_t>(ly) * static_cast<std::size_t>(roiW);
        for (int lx = 0; lx < roiW; ++lx) {
            const double dx = (static_cast<double>(lx) - ecx) * invA;
            const double r = std::sqrt(dx * dx + dy * dy);
            if (r >= 1.0) {
                mask[rowOff + static_cast<std::size_t>(lx)] = 0.0f;
                continue;
            }

            float acc = 0.0f;
            for (int t = -kRadius; t <= kRadius; ++t) {
                const int ny = ly + t;
                if (ny >= 0 && ny < roiH) {
                    acc += kernel[static_cast<std::size_t>(t + kRadius)] *
                           temp[static_cast<std::size_t>(ny) * static_cast<std::size_t>(roiW) +
                                static_cast<std::size_t>(lx)];
                }
            }

            const float outerClip = (r <= 0.88) ? 1.0f : static_cast<float>(1.0 - smoothstep01((r - 0.88) / 0.12));
            mask[rowOff + static_cast<std::size_t>(lx)] = std::clamp(acc * outerClip, 0.0f, 1.0f);
        }
    }

    return mask;
}

// ============================================================================
// 算法名称：局部保边双边滤波（ROI Bilateral Filter with LUT Acceleration）
// 数学公式：
//   I_out(x, y) = [ Σ_(i,j) G_σs(i, j) * G_σr(||I(x+i, y+j) - I(x, y)||) * I(x+i, y+j) ]
//                 / [ Σ_(i,j) G_σs(i, j) * G_σr(||I(x+i, y+j) - I(x, y)||) ]
//   其中：
//     G_σs(i, j) = exp(-(i² + j²) / (2 * σ_s²))
//     G_σr(Δ)    = exp(-(ΔR² + ΔG² + ΔB²) / (6 * σ_r²))
// 加速优化：
//   1. 预先生成空域权重表与 RGB 欧氏距离平方查表 LUT（右移 4 位量化，容量 12193），
//      内层像素循环零 std::exp 调用；
//   2. 仅对掩码 mask[idx] > 1e-4 的前景肤色像素执行滤波，椭圆外像素 O(1) 跳过。
// 边界处理：邻域越界采用 BorderMode::Clamp 边缘延伸；保留原 Alpha。
// 时间复杂度：O(N_active * (2r + 1)²)
// ============================================================================
ImageBuffer bilateralFilterROI(const ImageBuffer &src,
                               int roiX, int roiY,
                               int roiW, int roiH,
                               const std::vector<float> &mask,
                               int radius,
                               double sigmaSpace,
                               double sigmaRange)
{
    ImageBuffer out(roiW, roiH);
    if (src.empty() || roiW <= 0 || roiH <= 0) return out;

    const int r = std::clamp(radius, 1, 12);
    const double sSpace = std::max(0.5, sigmaSpace);
    const double sRange = std::max(1.0, sigmaRange);
    const int kSize = 2 * r + 1;

    // 预计算空域高斯权重表
    std::vector<float> spaceKernel(static_cast<std::size_t>(kSize * kSize));
    const double invTwoSigmaS2 = 1.0 / (2.0 * sSpace * sSpace);
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            const double d2 = static_cast<double>(dx * dx + dy * dy);
            spaceKernel[static_cast<std::size_t>((dy + r) * kSize + (dx + r))] =
                static_cast<float>(std::exp(-d2 * invTwoSigmaS2));
        }
    }

    // 预计算 RGB 欧氏距离平方值域高斯 LUT（max = 3 * 255^2 = 195075, >> 4 => 12192）
    constexpr int kLutSize = (3 * 255 * 255) / 16 + 2;
    std::vector<float> rangeLut(static_cast<std::size_t>(kLutSize));
    const double invRangeDenom = 1.0 / (6.0 * sRange * sRange);
    for (int i = 0; i < kLutSize; ++i) {
        const double distSq = static_cast<double>(i * 16);
        rangeLut[static_cast<std::size_t>(i)] = static_cast<float>(std::exp(-distSq * invRangeDenom));
    }

    const int srcW = src.width();
    const int srcH = src.height();
    const bool hasMask = (mask.size() == static_cast<std::size_t>(roiW) * static_cast<std::size_t>(roiH));

    for (int ly = 0; ly < roiH; ++ly) {
        const int sy = std::clamp(roiY + ly, 0, srcH - 1);
        std::uint8_t *dstRow = out.row(ly);
        const std::size_t maskRowOff = static_cast<std::size_t>(ly) * static_cast<std::size_t>(roiW);

        for (int lx = 0; lx < roiW; ++lx) {
            const int sx = std::clamp(roiX + lx, 0, srcW - 1);
            const std::uint8_t *center = src.pixel(sx, sy);
            std::uint8_t *dp = dstRow + static_cast<std::size_t>(lx) * 4;

            if (hasMask && mask[maskRowOff + static_cast<std::size_t>(lx)] <= 1e-4f) {
                dp[0] = center[0];
                dp[1] = center[1];
                dp[2] = center[2];
                dp[3] = center[3];
                continue;
            }

            const int cr = center[0];
            const int cg = center[1];
            const int cb = center[2];

            float sumR = 0.0f, sumG = 0.0f, sumB = 0.0f, sumW = 0.0f;

            for (int dy = -r; dy <= r; ++dy) {
                const int ny = sampleIndex(sy + dy, srcH, BorderMode::Clamp);
                const std::uint8_t *nRow = src.row(ny);
                const float *spRow = spaceKernel.data() + static_cast<std::size_t>((dy + r) * kSize);

                for (int dx = -r; dx <= r; ++dx) {
                    const int nx = sampleIndex(sx + dx, srcW, BorderMode::Clamp);
                    const std::uint8_t *np = nRow + static_cast<std::size_t>(nx) * 4;

                    const int dr = static_cast<int>(np[0]) - cr;
                    const int dg = static_cast<int>(np[1]) - cg;
                    const int db = static_cast<int>(np[2]) - cb;
                    const int distKey = (dr * dr + dg * dg + db * db) >> 4;
                    const float wt = spRow[dx + r] * rangeLut[static_cast<std::size_t>(distKey)];

                    sumR += wt * static_cast<float>(np[0]);
                    sumG += wt * static_cast<float>(np[1]);
                    sumB += wt * static_cast<float>(np[2]);
                    sumW += wt;
                }
            }

            if (sumW > 1e-6f) {
                const float invW = 1.0f / sumW;
                dp[0] = clamp8(static_cast<double>(sumR * invW));
                dp[1] = clamp8(static_cast<double>(sumG * invW));
                dp[2] = clamp8(static_cast<double>(sumB * invW));
            } else {
                dp[0] = center[0];
                dp[1] = center[1];
                dp[2] = center[2];
            }
            dp[3] = center[3];
        }
    }

    return out;
}

// ============================================================================
// 算法名称：局部人脸美颜管线（磨皮 + 自然美白 + 红润度，背景零改动）
// 流程：
//   1. 确定目标人脸区域列表（若未传入且允许自动检测则调用 detectFaces）；
//   2. 仅遍历每个人脸 ROI：
//      - 构建高斯羽化椭圆/肤色掩码 M ∈ [0, 1]（椭圆外严格为 0）；
//      - 在 M > 0 区域执行保边双边滤波磨皮并按 M * skinSmooth 融合；
//      - 应用对数提亮 LUT 实现不发灰、不过曝的自然美白；
//      - 在 YCbCr 空间微调 Cr/Cb 提升自然红润气色；
//   3. 严格跳过 M <= 1e-5 及 ROI 外全部像素，保证背景与非人脸区域零改动。
// 时间复杂度：O(Σ_faces N_active_face * (2r + 1)²)
// ============================================================================
void applyFaceBeautyInPlace(ImageBuffer &canvas, const BeautyParams &params)
{
    if (canvas.empty() || !params.isActive()) return;

    std::vector<FaceRect> autoFaces;
    const std::vector<FaceRect> *faceList = &params.faces;
    if (faceList->empty() && params.autoDetectIfEmpty) {
        autoFaces = detectFaces(canvas);
        faceList = &autoFaces;
    }
    if (faceList->empty()) return;

    const double smooth01 = std::clamp(params.skinSmooth / 100.0, 0.0, 1.0);
    const double whiten01 = std::clamp(params.whitening / 100.0, 0.0, 1.0);
    const double rosy01 = std::clamp(params.rosy / 100.0, 0.0, 1.0);

    std::uint8_t whitenLut[256];
    if (whiten01 > kEps) {
        buildWhiteningLut(whiten01, whitenLut);
    }

    const int imgW = canvas.width();
    const int imgH = canvas.height();

    for (const FaceRect &fr : *faceList) {
        const int x0 = std::clamp(static_cast<int>(std::floor(fr.x * imgW)), 0, imgW - 1);
        const int y0 = std::clamp(static_cast<int>(std::floor(fr.y * imgH)), 0, imgH - 1);
        const int x1 = std::clamp(static_cast<int>(std::ceil((fr.x + fr.width) * imgW)), x0 + 1, imgW);
        const int y1 = std::clamp(static_cast<int>(std::ceil((fr.y + fr.height) * imgH)), y0 + 1, imgH);
        const int roiW = x1 - x0;
        const int roiH = y1 - y0;
        if (roiW < 4 || roiH < 4) continue;

        const std::vector<float> mask = buildFaceMaskROI(canvas, x0, y0, roiW, roiH, params.useSkinMask);

        ImageBuffer smoothedROI;
        if (smooth01 > kEps) {
            const int minSide = std::min(roiW, roiH);
            const int radius = std::clamp(static_cast<int>(std::lround(minSide * 0.022)), 3, 8);
            const double sigmaSpace = std::max(1.5, static_cast<double>(radius) * 0.75);
            const double sigmaRange = 14.0 + 28.0 * smooth01;
            smoothedROI = bilateralFilterROI(canvas, x0, y0, roiW, roiH, mask,
                                             radius, sigmaSpace, sigmaRange);
        }

        for (int ly = 0; ly < roiH; ++ly) {
            std::uint8_t *dstRow = canvas.row(y0 + ly);
            const std::uint8_t *smRow = smoothedROI.empty() ? nullptr : smoothedROI.row(ly);
            const std::size_t maskRowOff = static_cast<std::size_t>(ly) * static_cast<std::size_t>(roiW);

            for (int lx = 0; lx < roiW; ++lx) {
                const float m = mask[maskRowOff + static_cast<std::size_t>(lx)];
                if (m <= 1e-5f) continue; // 掩码外像素严格不修改

                std::uint8_t *dp = dstRow + static_cast<std::size_t>(x0 + lx) * 4;
                double r = static_cast<double>(dp[0]);
                double g = static_cast<double>(dp[1]);
                double b = static_cast<double>(dp[2]);

                // 1. 保边双边滤波磨皮混合
                if (smRow) {
                    const std::uint8_t *sp = smRow + static_cast<std::size_t>(lx) * 4;
                    const double t = static_cast<double>(m) * smooth01;
                    const double invT = 1.0 - t;
                    r = invT * r + t * static_cast<double>(sp[0]);
                    g = invT * g + t * static_cast<double>(sp[1]);
                    b = invT * b + t * static_cast<double>(sp[2]);
                }

                // 2. 对数曲线自然美白
                if (whiten01 > kEps) {
                    const std::uint8_t ri = clamp8(r);
                    const std::uint8_t gi = clamp8(g);
                    const std::uint8_t bi = clamp8(b);
                    const double tm = static_cast<double>(m);
                    const double invTm = 1.0 - tm;
                    r = invTm * r + tm * static_cast<double>(whitenLut[ri]);
                    g = invTm * g + tm * static_cast<double>(whitenLut[gi]);
                    b = invTm * b + tm * static_cast<double>(whitenLut[bi]);
                }

                // 3. YCbCr 空间自然红润度调节
                if (rosy01 > kEps) {
                    color::YCbCr ycc = color::rgbToYCbCr(clamp8(r), clamp8(g), clamp8(b));
                    const double factor = rosy01 * static_cast<double>(m);
                    ycc.cr = std::clamp(ycc.cr + 13.0 * factor, 0.0, 255.0);
                    ycc.cb = std::clamp(ycc.cb - 2.5 * factor, 0.0, 255.0);
                    std::uint8_t rr, gg, bb;
                    color::yCbCrToRgb(ycc, rr, gg, bb);
                    dp[0] = rr;
                    dp[1] = gg;
                    dp[2] = bb;
                } else {
                    dp[0] = clamp8(r);
                    dp[1] = clamp8(g);
                    dp[2] = clamp8(b);
                }
                // Alpha 通道原样保留
            }
        }
    }
}

ImageBuffer applyFaceBeauty(const ImageBuffer &src, const BeautyParams &params)
{
    if (src.empty()) return {};
    ImageBuffer dst = src.clone();
    applyFaceBeautyInPlace(dst, params);
    return dst;
}

} // namespace beauty
} // namespace dsp

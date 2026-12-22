// ============================================================================
//  ImageBuffer.h —— 自研图像数据结构（纯标准 C++，禁止包含任何 Qt 头文件）
//
//  设计说明：
//    * 内存布局：行优先（row-major），每像素 4 个 8bit 通道 RGBA，与 QImage
//      Format_RGBA8888 完全一致，桥接层只需一次 memcpy 即可互转。
//    * 边界处理策略：所有卷积 / 采样类算法通过 BorderMode 显式选择
//      “边缘截断(Clamp) / 镜像(Mirror) / 零填充(Zero)”，并给出统一实现
//       sampleIndex()，避免各算法重复写边界判断。
//    * 坐标约定：x 向右、y 向下，原点在左上角，与屏幕坐标系一致。
// ============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace dsp {

/// 边界填充模式
enum class BorderMode {
    Clamp,   ///< 越界坐标夹紧到 [0, size-1]（等价于复制边缘像素）
    Mirror,  ///< 越界坐标关于边缘镜像（不含边缘本身，如 -1 -> 1）
    Zero     ///< 越界取 0（等价于零填充）
};

/// 8bit RGBA 图像缓冲区
class ImageBuffer {
public:
    ImageBuffer() = default;
    ImageBuffer(int width, int height);

    // ------------------------------------------------------------ 基础信息
    int width() const noexcept { return m_width; }
    int height() const noexcept { return m_height; }
    bool empty() const noexcept { return m_width <= 0 || m_height <= 0; }
    std::size_t pixelCount() const noexcept
    {
        return static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
    }
    std::size_t byteCount() const noexcept { return m_data.size(); }

    // ------------------------------------------------------------ 像素访问
    std::uint8_t *data() noexcept { return m_data.data(); }
    const std::uint8_t *data() const noexcept { return m_data.data(); }
    std::uint8_t *row(int y) noexcept
    {
        return m_data.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(m_width) * 4;
    }
    const std::uint8_t *row(int y) const noexcept
    {
        return m_data.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(m_width) * 4;
    }
    std::uint8_t *pixel(int x, int y) noexcept { return row(y) + static_cast<std::size_t>(x) * 4; }
    const std::uint8_t *pixel(int x, int y) const noexcept
    {
        return row(y) + static_cast<std::size_t>(x) * 4;
    }

    /// 越界安全读取（按 BorderMode 处理），返回 RGBA 四通道指针所指的单个通道值
    std::uint8_t at(int x, int y, int channel, BorderMode mode = BorderMode::Clamp) const noexcept;

    /// 重新分配尺寸，全部填充为 0（透明黑）
    void allocate(int width, int height);
    /// 重新分配尺寸，全部填充为指定 RGBA 值
    void fill(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255);

    ImageBuffer clone() const { return *this; }

private:
    int m_width = 0;
    int m_height = 0;
    std::vector<std::uint8_t> m_data;  ///< 长度 = width * height * 4
};

/// 将越界的一维坐标按 BorderMode 映射到 [0, size-1]（Zero 模式越界返回 -1）
int sampleIndex(int i, int size, BorderMode mode) noexcept;

/// 将 0..255 的浮点值安全饱和为 uint8_t
inline std::uint8_t clamp8(double v) noexcept
{
    if (v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return static_cast<std::uint8_t>(v + 0.5);
}

} // namespace dsp

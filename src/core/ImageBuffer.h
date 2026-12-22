#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace dsp {

// 图像边界采样模式
enum class BorderMode {
    Clamp,   // 边缘像素延伸
    Mirror,  // 关于边界镜像
    Zero     // 越界补 0
};

// 8 位 RGBA 图像缓冲区（行优先，与 QImage::Format_RGBA8888 内存布局一致）
class ImageBuffer {
public:
    ImageBuffer() = default;
    ImageBuffer(int width, int height);

    int width() const noexcept { return m_width; }
    int height() const noexcept { return m_height; }
    bool empty() const noexcept { return m_width <= 0 || m_height <= 0; }
    std::size_t pixelCount() const noexcept
    {
        return static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
    }
    std::size_t byteCount() const noexcept { return m_data.size(); }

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

    // 带边界处理的单通道读取
    std::uint8_t at(int x, int y, int channel, BorderMode mode = BorderMode::Clamp) const noexcept;

    void allocate(int width, int height);
    void fill(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255);

    ImageBuffer clone() const { return *this; }

private:
    int m_width = 0;
    int m_height = 0;
    std::vector<std::uint8_t> m_data;
};

// 将越界下标映射到 [0, size-1]，Zero 模式下越界返回 -1
int sampleIndex(int i, int size, BorderMode mode) noexcept;

inline std::uint8_t clamp8(double v) noexcept
{
    if (v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return static_cast<std::uint8_t>(v + 0.5);
}

} // namespace dsp

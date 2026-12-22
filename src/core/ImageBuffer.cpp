// ============================================================================
//  ImageBuffer.cpp —— ImageBuffer 实现
// ============================================================================
#include "ImageBuffer.h"

namespace dsp {

ImageBuffer::ImageBuffer(int width, int height) { allocate(width, height); }

void ImageBuffer::allocate(int width, int height)
{
    m_width = width > 0 ? width : 0;
    m_height = height > 0 ? height : 0;
    m_data.assign(pixelCount() * 4, 0);
}

void ImageBuffer::fill(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a)
{
    for (std::size_t i = 0; i + 3 < m_data.size(); i += 4) {
        m_data[i + 0] = r;
        m_data[i + 1] = g;
        m_data[i + 2] = b;
        m_data[i + 3] = a;
    }
}

int sampleIndex(int i, int size, BorderMode mode) noexcept
{
    if (size <= 0) return -1;
    if (i >= 0 && i < size) return i;
    switch (mode) {
    case BorderMode::Clamp:
        return i < 0 ? 0 : size - 1;
    case BorderMode::Mirror: {
        // 关于边缘镜像：-1 -> 1, -2 -> 2, size -> size-2 ...
        while (i < 0 || i >= size) {
            if (i < 0) i = -i;                    // -1 -> 1
            if (i >= size) i = 2 * (size - 1) - i; // size -> size-2
        }
        return i;
    }
    case BorderMode::Zero:
    default:
        return -1;
    }
}

std::uint8_t ImageBuffer::at(int x, int y, int channel, BorderMode mode) const noexcept
{
    const int sx = sampleIndex(x, m_width, mode);
    const int sy = sampleIndex(y, m_height, mode);
    if (sx < 0 || sy < 0) return 0;
    return pixel(sx, sy)[channel];
}

} // namespace dsp

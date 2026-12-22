// Minimal RGBA raster and PNG encoder for the generated skin image.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace tagbuttons {

// 0xRRGGBBAA
using Color = std::uint32_t;

struct Image {
    int width = 0;
    int height = 0;
    std::vector<Color> pixels;  // row-major, width * height

    Image() = default;
    Image(int w, int h, Color fill);

    Color At(int x, int y) const;
    void FillRect(int x, int y, int w, int h, Color color);
    // Filled rectangle with rounded corners and a one-pixel border.
    void FillRoundRect(int x, int y, int w, int h, int radius, Color fill, Color border);
    // Paints `color` over the pixels of the box (x, y, w, h) where `inside`
    // holds, anti-aliased with 4x4 samples per pixel. `inside` gets
    // coordinates relative to the box (pixel centres at +0.5).
    void Paint(int x, int y, int w, int h, Color color,
               const std::function<bool(double, double)>& inside);
};

// Encodes the image as an 8-bit RGBA PNG (fixed-Huffman deflate, no
// dependencies).
std::string EncodePng(const Image& image);

std::uint32_t Crc32(const unsigned char* data, size_t size, std::uint32_t crc = 0);

}  // namespace tagbuttons

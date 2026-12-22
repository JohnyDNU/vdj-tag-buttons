#include "image.h"

#include <vector>

#include <algorithm>

namespace tagbuttons {

Image::Image(int w, int h, Color fill)
    : width(w), height(h), pixels(static_cast<size_t>(w) * static_cast<size_t>(h), fill) {}

Color Image::At(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height) return 0;
    return pixels[static_cast<size_t>(y) * width + x];
}

void Image::FillRect(int x, int y, int w, int h, Color color) {
    const int x0 = std::max(x, 0), y0 = std::max(y, 0);
    const int x1 = std::min(x + w, width), y1 = std::min(y + h, height);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) pixels[static_cast<size_t>(py) * width + px] = color;
    }
}

void Image::FillRoundRect(int x, int y, int w, int h, int radius, Color fill, Color border) {
    radius = std::max(0, std::min(radius, std::min(w, h) / 2));
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            // Distance test against the corner circles; pixels outside are skipped.
            const int cx = px < radius ? radius - 1 - px : (px >= w - radius ? px - (w - radius) : -1);
            const int cy = py < radius ? radius - 1 - py : (py >= h - radius ? py - (h - radius) : -1);
            bool edge = px == 0 || py == 0 || px == w - 1 || py == h - 1;
            if (cx >= 0 && cy >= 0) {
                const int d2 = cx * cx + cy * cy;
                if (d2 > radius * radius) continue;
                if (d2 > (radius - 1) * (radius - 1)) edge = true;
            }
            const int tx = x + px, ty = y + py;
            if (tx < 0 || ty < 0 || tx >= width || ty >= height) continue;
            pixels[static_cast<size_t>(ty) * width + tx] = edge ? border : fill;
        }
    }
}

std::uint32_t Crc32(const unsigned char* data, size_t size, std::uint32_t crc) {
    static std::uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        ready = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

void Image::Paint(int x, int y, int w, int h, Color color,
                  const std::function<bool(double, double)>& inside) {
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            const int ix = x + px, iy = y + py;
            if (ix < 0 || iy < 0 || ix >= width || iy >= height) continue;
            int hits = 0;
            for (int sy = 0; sy < 4; ++sy) {
                for (int sx = 0; sx < 4; ++sx) {
                    if (inside(px + (sx + 0.5) / 4.0, py + (sy + 0.5) / 4.0)) ++hits;
                }
            }
            if (hits == 0) continue;
            Color& dst = pixels[static_cast<size_t>(iy) * width + ix];
            Color out = 0xFF;
            for (int shift = 8; shift <= 24; shift += 8) {
                const unsigned a = (color >> shift) & 0xFF, b = (dst >> shift) & 0xFF;
                out |= static_cast<Color>((a * hits + b * (16 - hits)) / 16) << shift;
            }
            dst = out;
        }
    }
}

namespace {

void PutU32(std::string& out, std::uint32_t v) {
    out += static_cast<char>((v >> 24) & 0xFF);
    out += static_cast<char>((v >> 16) & 0xFF);
    out += static_cast<char>((v >> 8) & 0xFF);
    out += static_cast<char>(v & 0xFF);
}

void PutChunk(std::string& out, const char* type, const std::string& data) {
    PutU32(out, static_cast<std::uint32_t>(data.size()));
    std::string body(type, 4);
    body += data;
    out += body;
    PutU32(out, Crc32(reinterpret_cast<const unsigned char*>(body.data()), body.size()));
}

// LSB-first bit writer for deflate.
class BitWriter {
public:
    explicit BitWriter(std::string& out) : out_(out) {}
    void Bits(std::uint32_t value, int count) {
        for (int i = 0; i < count; ++i) {
            acc_ |= ((value >> i) & 1u) << nbits_;
            if (++nbits_ == 8) Flush();
        }
    }
    // Huffman codes are written most significant bit first.
    void Code(std::uint32_t code, int length) {
        for (int i = length - 1; i >= 0; --i) Bits((code >> i) & 1u, 1);
    }
    void Finish() {
        if (nbits_ > 0) Flush();
    }

private:
    void Flush() {
        out_ += static_cast<char>(acc_);
        acc_ = 0;
        nbits_ = 0;
    }
    std::string& out_;
    std::uint32_t acc_ = 0;
    int nbits_ = 0;
};

// Fixed Huffman code of a literal/length symbol (RFC 1951, 3.2.6).
void PutSymbol(BitWriter& w, int symbol) {
    if (symbol < 144) w.Code(0x30 + symbol, 8);
    else if (symbol < 256) w.Code(0x190 + symbol - 144, 9);
    else if (symbol < 280) w.Code(symbol - 256, 7);
    else w.Code(0xC0 + symbol - 280, 8);
}

const int kLengthBase[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                           31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const int kLengthExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                            2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const int kDistBase[] = {1,   2,   3,   4,    5,    7,    9,    13,    17,    25,
                         33,  49,  65,  97,   129,  193,  257,  385,   513,   769,
                         1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const int kDistExtra[] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                          6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

void PutMatch(BitWriter& w, int length, int distance) {
    int i = 28;
    while (kLengthBase[i] > length) --i;
    PutSymbol(w, 257 + i);
    w.Bits(static_cast<std::uint32_t>(length - kLengthBase[i]), kLengthExtra[i]);
    int d = 29;
    while (kDistBase[d] > distance) --d;
    w.Code(static_cast<std::uint32_t>(d), 5);
    w.Bits(static_cast<std::uint32_t>(distance - kDistBase[d]), kDistExtra[d]);
}

// zlib stream: one fixed-Huffman deflate block with greedy LZ77 matching
// (hash of 3 bytes, most recent position only). Enough for the flat colours
// of the skin image.
std::string ZlibCompress(const std::string& raw) {
    std::string out;
    out += static_cast<char>(0x78);
    out += static_cast<char>(0x01);
    BitWriter w(out);
    w.Bits(1, 1);  // final block
    w.Bits(1, 2);  // fixed Huffman
    const auto* data = reinterpret_cast<const unsigned char*>(raw.data());
    const size_t n = raw.size();
    constexpr size_t kWindow = 32768, kHashSize = 1 << 15;
    std::vector<long long> head(kHashSize, -1);
    auto hash = [&](size_t i) {
        return ((data[i] << 10) ^ (data[i + 1] << 5) ^ data[i + 2]) & (kHashSize - 1);
    };
    size_t i = 0;
    while (i < n) {
        int bestLen = 0, bestDist = 0;
        if (i + 3 <= n) {
            const size_t h = hash(i);
            const long long candidate = head[h];
            head[h] = static_cast<long long>(i);
            // The previous pixel is the best guess for flat areas.
            const size_t tries[2] = {candidate >= 0 ? static_cast<size_t>(candidate) : i,
                                     i >= 4 ? i - 4 : i};
            for (size_t c : tries) {
                if (c >= i || i - c > kWindow) continue;
                int len = 0;
                while (len < 258 && i + len < n && data[c + len] == data[i + len]) ++len;
                if (len > bestLen) {
                    bestLen = len;
                    bestDist = static_cast<int>(i - c);
                }
            }
        }
        if (bestLen >= 3) {
            PutMatch(w, bestLen, bestDist);
            for (size_t k = 1; k < static_cast<size_t>(bestLen) && i + k + 3 <= n; ++k) {
                head[hash(i + k)] = static_cast<long long>(i + k);
            }
            i += static_cast<size_t>(bestLen);
        } else {
            PutSymbol(w, data[i]);
            ++i;
        }
    }
    PutSymbol(w, 256);  // end of block
    w.Finish();

    std::uint32_t a = 1, b = 0;
    for (unsigned char c : raw) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    PutU32(out, (b << 16) | a);
    return out;
}

}  // namespace

std::string EncodePng(const Image& image) {
    std::string png("\x89PNG\r\n\x1a\n", 8);

    std::string header;
    PutU32(header, static_cast<std::uint32_t>(image.width));
    PutU32(header, static_cast<std::uint32_t>(image.height));
    header += static_cast<char>(8);  // bit depth
    header += static_cast<char>(6);  // color type RGBA
    header += '\0';                  // compression
    header += '\0';                  // filter
    header += '\0';                  // interlace
    PutChunk(png, "IHDR", header);

    std::string raw;
    raw.reserve(static_cast<size_t>(image.height) * (static_cast<size_t>(image.width) * 4 + 1));
    for (int y = 0; y < image.height; ++y) {
        raw += '\0';  // filter type: none
        for (int x = 0; x < image.width; ++x) {
            const Color c = image.pixels[static_cast<size_t>(y) * image.width + x];
            raw += static_cast<char>((c >> 24) & 0xFF);
            raw += static_cast<char>((c >> 16) & 0xFF);
            raw += static_cast<char>((c >> 8) & 0xFF);
            raw += static_cast<char>(c & 0xFF);
        }
    }
    PutChunk(png, "IDAT", ZlibCompress(raw));
    PutChunk(png, "IEND", std::string());
    return png;
}

}  // namespace tagbuttons

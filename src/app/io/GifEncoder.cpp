#include "GifEncoder.h"

#include <QByteArray>
#include <QSaveFile>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace
{

constexpr int kMinCodeSize = 8;
constexpr int kClearCode = 256;
constexpr int kEoiCode = 257;
constexpr int kMaxCode = 4096;

constexpr std::array<int, 16> kBayer4x4 = {
     0,  8,  2, 10,
    12,  4, 14,  6,
     3, 11,  1,  9,
    15,  7, 13,  5
};

inline void appendLe16(QByteArray &buf, uint16_t v)
{
    buf.append(static_cast<char>(v & 0xFFu));
    buf.append(static_cast<char>((v >> 8) & 0xFFu));
}

struct PaletteEntry
{
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
};

std::array<PaletteEntry, 256> buildMangaGlobalPalette()
{
    std::array<PaletteEntry, 256> pal{};
    int idx = 0;
    // 0..215: 6x6x6 RGB cube
    for (int r = 0; r < 6; ++r) {
        for (int g = 0; g < 6; ++g) {
            for (int b = 0; b < 6; ++b) {
                pal[idx++] = PaletteEntry{
                    static_cast<uint8_t>(r * 51),
                    static_cast<uint8_t>(g * 51),
                    static_cast<uint8_t>(b * 51)
                };
            }
        }
    }
    // 216..255: 40-level pure grayscale ramp for crisp B&W manga ink & screentones
    for (int i = 0; i < 40; ++i) {
        const uint8_t v = static_cast<uint8_t>(std::lround((i * 255.0) / 39.0));
        pal[idx++] = PaletteEntry{ v, v, v };
    }
    return pal;
}

inline uint8_t quantizePixel(int r, int g, int b, int x, int y)
{
    const int dither = kBayer4x4[(y & 3) * 4 + (x & 3)] - 8; // -8..+7
    const int maxDiff = std::max({ std::abs(r - g), std::abs(g - b), std::abs(r - b) });
    if (maxDiff <= 6) {
        // Map directly onto the 40-level pure grayscale ramp (indices 216..255)
        const int lum = std::clamp((r * 299 + g * 587 + b * 114) / 1000 + (dither / 2), 0, 255);
        const int gi = std::clamp(static_cast<int>(std::lround((lum * 39.0) / 255.0)), 0, 39);
        return static_cast<uint8_t>(216 + gi);
    }
    const int dr = std::clamp(r + dither * 2, 0, 255);
    const int dg = std::clamp(g + dither * 2, 0, 255);
    const int db = std::clamp(b + dither * 2, 0, 255);
    const int ri = std::clamp((dr + 25) / 51, 0, 5);
    const int gi = std::clamp((dg + 25) / 51, 0, 5);
    const int bi = std::clamp((db + 25) / 51, 0, 5);
    return static_cast<uint8_t>(ri * 36 + gi * 6 + bi);
}

class LzwBitWriter
{
public:
    void writeCode(int code, int bitWidth)
    {
        m_bitBuf |= (static_cast<uint32_t>(code) << m_bitCount);
        m_bitCount += bitWidth;
        while (m_bitCount >= 8) {
            emitByte(static_cast<uint8_t>(m_bitBuf & 0xFFu));
            m_bitBuf >>= 8;
            m_bitCount -= 8;
        }
    }

    QByteArray finish()
    {
        if (m_bitCount > 0) {
            emitByte(static_cast<uint8_t>(m_bitBuf & 0xFFu));
            m_bitBuf = 0;
            m_bitCount = 0;
        }
        flushBlock();
        m_out.append('\0'); // Block terminator
        return m_out;
    }

private:
    void emitByte(uint8_t b)
    {
        m_block[m_blockLen++] = static_cast<char>(b);
        if (m_blockLen == 255) {
            flushBlock();
        }
    }

    void flushBlock()
    {
        if (m_blockLen > 0) {
            m_out.append(static_cast<char>(m_blockLen));
            m_out.append(m_block.data(), m_blockLen);
            m_blockLen = 0;
        }
    }

    uint32_t m_bitBuf = 0;
    int m_bitCount = 0;
    std::array<char, 255> m_block{};
    int m_blockLen = 0;
    QByteArray m_out;
};

QByteArray encodeLzw(const std::vector<uint8_t> &indices)
{
    LzwBitWriter bw;
    // Open-addressing hash table mapping (prefix << 8 | k) -> code (12-bit max)
    constexpr int kHashSize = 8192;
    std::vector<int> hashKeys(kHashSize, -1);
    std::vector<int> hashVals(kHashSize, -1);

    auto resetDict = [&]() {
        std::fill(hashKeys.begin(), hashKeys.end(), -1);
        std::fill(hashVals.begin(), hashVals.end(), -1);
    };

    int codeSize = kMinCodeSize + 1; // 9 bits
    int nextCode = kEoiCode + 1;     // 258
    resetDict();
    bw.writeCode(kClearCode, codeSize);

    if (indices.empty()) {
        bw.writeCode(kEoiCode, codeSize);
        return bw.finish();
    }

    int prefix = indices[0];
    for (size_t i = 1; i < indices.size(); ++i) {
        const uint8_t k = indices[i];
        const int key = (prefix << 8) | static_cast<int>(k);
        int slot = ((prefix << 5) ^ static_cast<int>(k)) & (kHashSize - 1);
        bool found = false;
        while (hashKeys[slot] != -1) {
            if (hashKeys[slot] == key) {
                prefix = hashVals[slot];
                found = true;
                break;
            }
            slot = (slot + 1) & (kHashSize - 1);
        }
        if (found) {
            continue;
        }

        bw.writeCode(prefix, codeSize);
        if (nextCode < kMaxCode) {
            hashKeys[slot] = key;
            hashVals[slot] = nextCode++;
            if (nextCode > (1 << codeSize) && codeSize < 12) {
                ++codeSize;
            }
        } else {
            bw.writeCode(kClearCode, codeSize);
            resetDict();
            codeSize = kMinCodeSize + 1;
            nextCode = kEoiCode + 1;
        }
        prefix = k;
    }

    bw.writeCode(prefix, codeSize);
    bw.writeCode(kEoiCode, codeSize);
    return bw.finish();
}

} // namespace

bool GifEncoder::writeAnimatedGif(
    const QString &filePath,
    const QList<GifFrame> &frames,
    int loopCount,
    QString *errorOut)
{
    if (frames.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("No frames provided for GIF export.");
        return false;
    }
    const QSize baseSize = frames.first().image.size();
    if (baseSize.width() <= 0 || baseSize.height() <= 0 || baseSize.width() > 65535 || baseSize.height() > 65535) {
        if (errorOut) *errorOut = QStringLiteral("Invalid GIF frame dimensions.");
        return false;
    }

    const auto palette = buildMangaGlobalPalette();
    QByteArray out;
    out.reserve(frames.size() * 16384);

    // Header
    out.append("GIF89a", 6);
    // Logical Screen Descriptor
    appendLe16(out, static_cast<uint16_t>(baseSize.width()));
    appendLe16(out, static_cast<uint16_t>(baseSize.height()));
    out.append(static_cast<char>(0xF7)); // GCT flag=1, color res=7 (8-bit), sort=0, GCT size=7 (256 entries)
    out.append(static_cast<char>(0xFF)); // Background color index (white in grayscale ramp)
    out.append(static_cast<char>(0x00)); // Pixel aspect ratio
    // Global Color Table (256 * 3 = 768 bytes)
    for (const PaletteEntry &pe : palette) {
        out.append(static_cast<char>(pe.r));
        out.append(static_cast<char>(pe.g));
        out.append(static_cast<char>(pe.b));
    }
    // Netscape 2.0 Application Extension (looping)
    out.append(static_cast<char>(0x21));
    out.append(static_cast<char>(0xFF));
    out.append(static_cast<char>(0x0B));
    out.append("NETSCAPE2.0", 11);
    out.append(static_cast<char>(0x03));
    out.append(static_cast<char>(0x01));
    appendLe16(out, static_cast<uint16_t>(std::clamp(loopCount, 0, 65535)));
    out.append(static_cast<char>(0x00));

    const int W = baseSize.width();
    const int H = baseSize.height();
    std::vector<uint8_t> indices(static_cast<size_t>(W) * static_cast<size_t>(H));

    for (const GifFrame &gf : frames) {
        QImage img = gf.image;
        if (img.size() != baseSize) {
            img = img.scaled(baseSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        img = img.convertToFormat(QImage::Format_RGBA8888);

        for (int y = 0; y < H; ++y) {
            const uint8_t *row = img.constScanLine(y);
            uint8_t *dst = indices.data() + static_cast<size_t>(y) * static_cast<size_t>(W);
            for (int x = 0; x < W; ++x) {
                const int a = row[x * 4 + 3];
                const int r = (row[x * 4 + 0] * a + 255 * (255 - a)) / 255;
                const int g = (row[x * 4 + 1] * a + 255 * (255 - a)) / 255;
                const int b = (row[x * 4 + 2] * a + 255 * (255 - a)) / 255;
                dst[x] = quantizePixel(r, g, b, x, y);
            }
        }

        // Graphic Control Extension
        const int delayCs = std::clamp(qRound(gf.delayMs / 10.0), 2, 65535);
        out.append(static_cast<char>(0x21));
        out.append(static_cast<char>(0xF9));
        out.append(static_cast<char>(0x04));
        out.append(static_cast<char>(0x04)); // Disposal: do not dispose (overwrite full frame)
        appendLe16(out, static_cast<uint16_t>(delayCs));
        out.append(static_cast<char>(0x00)); // Transparent index (unused)
        out.append(static_cast<char>(0x00)); // Block terminator

        // Image Descriptor
        out.append(static_cast<char>(0x2C));
        appendLe16(out, 0);
        appendLe16(out, 0);
        appendLe16(out, static_cast<uint16_t>(W));
        appendLe16(out, static_cast<uint16_t>(H));
        out.append(static_cast<char>(0x00)); // No local color table, non-interlaced

        // Image Data
        out.append(static_cast<char>(kMinCodeSize));
        out.append(encodeLzw(indices));
    }

    // Trailer
    out.append(static_cast<char>(0x3B));

    QSaveFile f(filePath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Cannot open GIF output path: %1").arg(filePath);
        return false;
    }
    if (f.write(out) != out.size() || !f.commit()) {
        if (errorOut) *errorOut = QStringLiteral("Failed writing GIF file: %1").arg(filePath);
        return false;
    }
    return true;
}

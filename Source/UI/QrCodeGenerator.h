#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace worship
{

/**
 * Self-contained, zero-dependency ISO/IEC 18004 QR Code Generator (Byte mode, ECC Level L, Versions 1-4).
 * Supports URLs up to 78 bytes (e.g., "http://192.168.100.254:8080") and renders razor-sharp
 * pixel-art QR codes onto an integer-scaled juce::Image with quiet zone.
 */
class QrCodeGenerator
{
public:
    struct Matrix
    {
        int size { 0 };
        std::vector<uint8_t> modules; // 1 = dark, 0 = light

        bool get(int x, int y) const noexcept
        {
            if (x < 0 || y < 0 || x >= size || y >= size)
                return false;
            return modules[static_cast<size_t>(y * size + x)] != 0;
        }
    };

    static Matrix encode(const std::string& text)
    {
        struct VersionSpec
        {
            int version;
            int size;
            int dataCodewords;
            int ecCodewords;
            int alignCenter; // 0 if none (v1)
        };

        // ISO/IEC 18004 Table 9 — ECC Level L, 1 RS block for Versions 1..4
        static constexpr VersionSpec kSpecs[4] = {
            { 1, 21, 19,  7,  0 },
            { 2, 25, 34, 10, 18 },
            { 3, 29, 55, 15, 22 },
            { 4, 33, 80, 20, 26 }
        };

        const size_t len = std::min<size_t>(text.size(), 78);
        const VersionSpec* spec = &kSpecs[3];
        for (const auto& s : kSpecs)
        {
            if (static_cast<int>(len) <= (s.dataCodewords - 2))
            {
                spec = &s;
                break;
            }
        }

        // 1. Encode Byte Mode bitstream: 0100 + 8-bit length + bytes + terminator + pad bytes
        std::vector<uint8_t> bits;
        bits.reserve(static_cast<size_t>(spec->dataCodewords * 8));
        auto pushBits = [&](uint32_t val, int count)
        {
            for (int i = count - 1; i >= 0; --i)
                bits.push_back(static_cast<uint8_t>((val >> i) & 1u));
        };

        pushBits(0x4u, 4); // Byte mode
        pushBits(static_cast<uint32_t>(len), 8);
        for (size_t i = 0; i < len; ++i)
            pushBits(static_cast<uint8_t>(text[i]), 8);

        const int maxDataBits = spec->dataCodewords * 8;
        const int termBits = std::min(4, maxDataBits - static_cast<int>(bits.size()));
        pushBits(0u, termBits);
        while ((bits.size() & 7u) != 0u)
            bits.push_back(0u);

        std::vector<uint8_t> dataBytes;
        dataBytes.reserve(static_cast<size_t>(spec->dataCodewords));
        for (size_t i = 0; i < bits.size(); i += 8)
        {
            uint8_t b = 0;
            for (int k = 0; k < 8; ++k)
                b = static_cast<uint8_t>((b << 1) | bits[i + static_cast<size_t>(k)]);
            dataBytes.push_back(b);
        }

        uint8_t padByte = 0xEC;
        while (static_cast<int>(dataBytes.size()) < spec->dataCodewords)
        {
            dataBytes.push_back(padByte);
            padByte = (padByte == 0xEC) ? 0x11 : 0xEC;
        }

        // 2. Reed-Solomon Error Correction over GF(256), primitive poly 0x11D
        const auto ecBytes = computeReedSolomon(dataBytes, spec->ecCodewords);
        std::vector<uint8_t> allCodewords = dataBytes;
        allCodewords.insert(allCodewords.end(), ecBytes.begin(), ecBytes.end());

        // 3. Function Patterns & Data Placement
        const int sz = spec->size;
        std::vector<uint8_t> baseMod(static_cast<size_t>(sz * sz), 0);
        std::vector<uint8_t> isFunc(static_cast<size_t>(sz * sz), 0);

        auto setFunc = [&](int x, int y, bool dark)
        {
            if (x >= 0 && y >= 0 && x < sz && y < sz)
            {
                baseMod[static_cast<size_t>(y * sz + x)] = dark ? 1u : 0u;
                isFunc[static_cast<size_t>(y * sz + x)]  = 1u;
            }
        };

        // Timing patterns
        for (int i = 0; i < sz; ++i)
        {
            setFunc(6, i, (i & 1) == 0);
            setFunc(i, 6, (i & 1) == 0);
        }

        // 3 Finder patterns + 1-module white separator
        auto drawFinder = [&](int cx, int cy)
        {
            for (int dy = -4; dy <= 4; ++dy)
            {
                for (int dx = -4; dx <= 4; ++dx)
                {
                    const int dist = std::max(std::abs(dx), std::abs(dy));
                    const bool dark = (dist != 2 && dist != 4);
                    setFunc(cx + dx, cy + dy, dark);
                }
            }
        };
        drawFinder(3, 3);
        drawFinder(sz - 4, 3);
        drawFinder(3, sz - 4);

        // Alignment pattern (Versions 2..4 have 1 center at (c, c))
        if (spec->alignCenter > 0)
        {
            const int ac = spec->alignCenter;
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx)
                    setFunc(ac + dx, ac + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
        }

        // Reserve Format Info cells + fixed Dark Module at (8, sz - 8)
        for (int i = 0; i <= 8; ++i)
        {
            setFunc(8, i, false);
            setFunc(i, 8, false);
        }
        for (int i = 0; i < 8; ++i)
            setFunc(sz - 1 - i, 8, false);
        for (int i = 0; i < 7; ++i)
            setFunc(8, sz - 1 - i, false);
        setFunc(8, sz - 8, true); // Dark module

        // Zig-zag codeword placement
        size_t bitIdx = 0;
        const size_t totalBits = allCodewords.size() * 8;
        for (int right = sz - 1; right >= 1; right -= 2)
        {
            if (right == 6)
                right = 5;
            const bool upward = (((right + 1) & 2) == 0);
            for (int vert = 0; vert < sz; ++vert)
            {
                const int y = upward ? (sz - 1 - vert) : vert;
                for (int j = 0; j < 2; ++j)
                {
                    const int x = right - j;
                    const size_t pos = static_cast<size_t>(y * sz + x);
                    if (isFunc[pos] == 0)
                    {
                        bool dark = false;
                        if (bitIdx < totalBits)
                        {
                            const uint8_t cw = allCodewords[bitIdx >> 3];
                            dark = ((cw >> (7 - (bitIdx & 7))) & 1u) != 0u;
                            ++bitIdx;
                        }
                        baseMod[pos] = dark ? 1u : 0u;
                    }
                }
            }
        }

        // 4. Evaluate all 8 ISO Masks and pick lowest penalty score
        int bestMask = 0;
        int bestPenalty = 0x7FFFFFFF;
        std::vector<uint8_t> bestModules;

        for (int mask = 0; mask < 8; ++mask)
        {
            auto cand = baseMod;
            applyMask(cand, isFunc, sz, mask);
            writeFormatBits(cand, sz, mask);
            const int pen = computePenalty(cand, sz);
            if (pen < bestPenalty)
            {
                bestPenalty = pen;
                bestMask    = mask;
                bestModules = std::move(cand);
            }
        }
        (void) bestMask;

        Matrix out;
        out.size    = sz;
        out.modules = std::move(bestModules);
        return out;
    }

    /** Renders QR code into a crisp low-res 1px-per-module juce::Image (with 2-module quiet zone). */
    static juce::Image renderToPixelImage(const std::string& text, int quietZoneModules = 2)
    {
        const auto qr = encode(text);
        const int imgSize = qr.size + quietZoneModules * 2;
        juce::Image img(juce::Image::RGB, imgSize, imgSize, false);
        juce::Graphics g(img);
        g.fillAll(juce::Colours::white);

        const juce::Colour darkCol(0xFF0B0D17);
        for (int y = 0; y < qr.size; ++y)
        {
            for (int x = 0; x < qr.size; ++x)
            {
                if (qr.get(x, y))
                    img.setPixelAt(x + quietZoneModules, y + quietZoneModules, darkCol);
            }
        }
        return img;
    }

private:
    static uint8_t gfMul(uint8_t x, uint8_t y) noexcept
    {
        uint8_t z = 0;
        for (int i = 7; i >= 0; --i)
        {
            z = static_cast<uint8_t>((z << 1) ^ ((z >> 7) * 0x11D));
            z ^= static_cast<uint8_t>(((y >> i) & 1u) * x);
        }
        return z;
    }

    static std::vector<uint8_t> computeReedSolomon(const std::vector<uint8_t>& data, int ecCount)
    {
        // Build generator polynomial coefficients (excluding leading x^ecCount term)
        std::vector<uint8_t> gen(static_cast<size_t>(ecCount), 0);
        gen[static_cast<size_t>(ecCount - 1)] = 1;
        uint8_t root = 1;
        for (int i = 0; i < ecCount; ++i)
        {
            for (int j = 0; j < ecCount; ++j)
            {
                gen[static_cast<size_t>(j)] = gfMul(gen[static_cast<size_t>(j)], root);
                if (j + 1 < ecCount)
                    gen[static_cast<size_t>(j)] ^= gen[static_cast<size_t>(j + 1)];
            }
            root = gfMul(root, 0x02);
        }

        std::vector<uint8_t> rem(static_cast<size_t>(ecCount), 0);
        for (uint8_t b : data)
        {
            const uint8_t factor = static_cast<uint8_t>(b ^ rem[0]);
            for (int j = 0; j < ecCount - 1; ++j)
                rem[static_cast<size_t>(j)] = rem[static_cast<size_t>(j + 1)];
            rem[static_cast<size_t>(ecCount - 1)] = 0;
            for (int j = 0; j < ecCount; ++j)
                rem[static_cast<size_t>(j)] ^= gfMul(gen[static_cast<size_t>(j)], factor);
        }
        return rem;
    }

    static void applyMask(std::vector<uint8_t>& mod, const std::vector<uint8_t>& isFunc, int sz, int mask) noexcept
    {
        for (int y = 0; y < sz; ++y)
        {
            for (int x = 0; x < sz; ++x)
            {
                const size_t pos = static_cast<size_t>(y * sz + x);
                if (isFunc[pos] != 0)
                    continue;

                bool invert = false;
                switch (mask)
                {
                    case 0: invert = ((x + y) % 2) == 0; break;
                    case 1: invert = (y % 2) == 0; break;
                    case 2: invert = (x % 3) == 0; break;
                    case 3: invert = ((x + y) % 3) == 0; break;
                    case 4: invert = ((x / 3 + y / 2) % 2) == 0; break;
                    case 5: invert = ((x * y) % 2 + (x * y) % 3) == 0; break;
                    case 6: invert = (((x * y) % 2 + (x * y) % 3) % 2) == 0; break;
                    case 7: invert = (((x + y) % 2 + (x * y) % 3) % 2) == 0; break;
                    default: break;
                }
                if (invert)
                    mod[pos] ^= 1u;
            }
        }
    }

    static void writeFormatBits(std::vector<uint8_t>& mod, int sz, int mask) noexcept
    {
        // ECC Level L = 0b01
        const int data = (1 << 3) | (mask & 7);
        int rem = data;
        for (int i = 0; i < 10; ++i)
            rem = (rem << 1) ^ ((rem >> 9) * 0x537);
        const int bits = ((data << 10) | rem) ^ 0x5412;

        auto put = [&](int x, int y, int bitIndex)
        {
            mod[static_cast<size_t>(y * sz + x)] = static_cast<uint8_t>((bits >> bitIndex) & 1);
        };

        // Copy 1 (around top-left finder)
        for (int i = 0; i <= 5; ++i) put(8, i, i);
        put(8, 7, 6);
        put(8, 8, 7);
        put(7, 8, 8);
        for (int i = 9; i < 15; ++i) put(14 - i, 8, i);

        // Copy 2 (top-right + bottom-left)
        for (int i = 0; i < 8; ++i)  put(sz - 1 - i, 8, i);
        for (int i = 8; i < 15; ++i) put(8, sz - 15 + i, i);
        mod[static_cast<size_t>((sz - 8) * sz + 8)] = 1u; // Fixed dark module
    }

    static int computePenalty(const std::vector<uint8_t>& mod, int sz) noexcept
    {
        int penalty = 0;

        // Rule 1: adjacent modules in same color (rows & cols)
        for (int y = 0; y < sz; ++y)
        {
            int runLen = 1;
            uint8_t runCol = mod[static_cast<size_t>(y * sz)];
            for (int x = 1; x < sz; ++x)
            {
                const uint8_t c = mod[static_cast<size_t>(y * sz + x)];
                if (c == runCol) { ++runLen; }
                else { if (runLen >= 5) penalty += 3 + (runLen - 5); runCol = c; runLen = 1; }
            }
            if (runLen >= 5) penalty += 3 + (runLen - 5);
        }
        for (int x = 0; x < sz; ++x)
        {
            int runLen = 1;
            uint8_t runCol = mod[static_cast<size_t>(x)];
            for (int y = 1; y < sz; ++y)
            {
                const uint8_t c = mod[static_cast<size_t>(y * sz + x)];
                if (c == runCol) { ++runLen; }
                else { if (runLen >= 5) penalty += 3 + (runLen - 5); runCol = c; runLen = 1; }
            }
            if (runLen >= 5) penalty += 3 + (runLen - 5);
        }

        // Rule 2: 2x2 blocks of same color
        for (int y = 0; y < sz - 1; ++y)
        {
            for (int x = 0; x < sz - 1; ++x)
            {
                const uint8_t c = mod[static_cast<size_t>(y * sz + x)];
                if (c == mod[static_cast<size_t>(y * sz + x + 1)]
                    && c == mod[static_cast<size_t>((y + 1) * sz + x)]
                    && c == mod[static_cast<size_t>((y + 1) * sz + x + 1)])
                {
                    penalty += 3;
                }
            }
        }

        // Rule 4: dark module balance
        int darkCount = 0;
        for (uint8_t c : mod) darkCount += c;
        const int total = sz * sz;
        const int k = std::abs(darkCount * 20 - total * 10) / total;
        penalty += k * 10;

        return penalty;
    }
};

} // namespace worship

#include "Ssd1306.hpp"

#include <algorithm>
#include <iterator>

namespace {
constexpr unsigned glyphWidth = 5;
constexpr unsigned glyphHeight = 7;
constexpr unsigned characterSpacing = 12;
constexpr unsigned leftMargin = 4;
constexpr unsigned pagesPerRow = 2;

// Each byte holds one column of a 5x7 glyph, with bit zero at the top.
struct Glyph {
    char character;
    std::uint8_t columns[glyphWidth];
};

constexpr Glyph font[] = {
    {' ', {0, 0, 0, 0, 0}},
    {'0', {0x3e, 0x51, 0x49, 0x45, 0x3e}},
    {'1', {0, 0x42, 0x7f, 0x40, 0}},
    {'2', {0x62, 0x51, 0x49, 0x49, 0x46}},
    {'3', {0x22, 0x41, 0x49, 0x49, 0x36}},
    {'4', {0x18, 0x14, 0x12, 0x7f, 0x10}},
    {'5', {0x27, 0x45, 0x45, 0x45, 0x39}},
    {'6', {0x3e, 0x49, 0x49, 0x49, 0x32}},
    {'7', {1, 0x71, 9, 5, 3}},
    {'8', {0x36, 0x49, 0x49, 0x49, 0x36}},
    {'9', {0x26, 0x49, 0x49, 0x49, 0x3e}},
    {'A', {0x7e, 0x09, 0x09, 0x09, 0x7e}},
    {'C', {0x3e, 0x41, 0x41, 0x41, 0x22}},
    {'E', {0x7f, 0x49, 0x49, 0x49, 0x41}},
    {'F', {0x7f, 9, 9, 9, 1}},
    {'L', {0x7f, 0x40, 0x40, 0x40, 0x40}},
    {'M', {0x7f, 2, 0x0c, 2, 0x7f}},
    {'N', {0x7f, 4, 8, 0x10, 0x7f}},
    {'P', {0x7f, 9, 9, 9, 6}},
    {'R', {0x7f, 9, 0x19, 0x29, 0x46}},
    {'S', {0x26, 0x49, 0x49, 0x49, 0x32}},
    {'T', {1, 1, 0x7f, 1, 1}},
    {'U', {0x3f, 0x40, 0x40, 0x40, 0x3f}},
    {'V', {0x1f, 0x20, 0x40, 0x20, 0x1f}},
    {'W', {0x7f, 0x20, 0x18, 0x20, 0x7f}},
    {'-', {8, 8, 8, 8, 8}},
    {'%', {0x63, 0x13, 8, 0x64, 0x63}},
};
}  // namespace

namespace fan {
bool Ssd1306::initialize()
{
    constexpr std::uint8_t commands[] = {
        0x00,                  // I2C command control byte.
        0xae,                  // Display off while configuring.
        0xd5, 0x80, 0xa8, 63,  // Display clock and 64 rows.
        0xd3, 0, 0x40,        // No vertical offset.
        0x8d, 0x14,           // Internal charge pump.
        0x20, 0x00,           // Horizontal addressing.
        0xa1, 0xc8,           // Panel orientation.
        0xda, 0x12,           // 128x64 panel configuration.
        0x81, 0x8f, 0xd9, 0xf1, 0xdb, 0x40,
        0xa4, 0xa6, 0x2e      // Use RAM, normal pixels, scrolling off.
    };
    constexpr std::uint8_t addresses[] = {0x3d, 0x3c};
    for (const auto address : addresses) {
        if (bus_.transaction(address, commands, {})) {
            address_ = address;
            return true;
        }
    }
    return false;
}

void Ssd1306::drawLine(unsigned row, const char* text)
{
    const unsigned pageOffset = row * pagesPerRow * width;
    unsigned x = leftMargin;
    for (; *text && x + 2 * glyphWidth <= width; ++text, x += characterSpacing) {
        const auto glyph = std::find_if(std::begin(font), std::end(font),
                                        [text](const Glyph& entry) { return entry.character == *text; });
        const auto& columns = (glyph == std::end(font) ? font[0] : *glyph).columns;
        for (unsigned column = 0; column < glyphWidth; ++column) {
            std::uint16_t pixels = 0;
            for (unsigned bit = 0; bit < glyphHeight; ++bit) {
                if (columns[column] & (1U << bit)) {
                    pixels |= 3U << (2U * bit);
                }
            }
            const unsigned offset = dataPrefixSize + pageOffset + x + 2 * column;
            frame_[offset] = frame_[offset + 1] = static_cast<std::uint8_t>(pixels);
            frame_[offset + width] = frame_[offset + width + 1] =
                static_cast<std::uint8_t>(pixels >> 8);
        }
    }
}

bool Ssd1306::show(const char* title, const char* first, const char* second, const char* third)
{
    const bool newConnection = address_ == 0;
    if (newConnection && !initialize()) {
        return false;
    }

    std::fill_n(frame_, sizeof frame_, 0);
    frame_[0] = 0x40;
    drawLine(0, title);
    drawLine(1, first);
    drawLine(2, second);
    drawLine(3, third);

    constexpr std::uint8_t window[] = {0x00, 0x21, 0, width - 1, 0x22, 0, pages - 1};
    constexpr std::uint8_t displayOn[] = {0x00, 0xaf};
    if (!bus_.transaction(address_, window, {}) ||
        !bus_.transaction(address_, frame_, {}) ||
        (newConnection && !bus_.transaction(address_, displayOn, {}))) {
        address_ = 0;
        return false;
    }
    return true;
}
}  // namespace fan

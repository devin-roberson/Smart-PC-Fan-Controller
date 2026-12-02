#pragma once

#include <hal/i2c.hpp>

namespace fan {
class Ssd1306 {
public:
    explicit Ssd1306(lab4::i2c& bus) : bus_(bus) {}
    bool show(const char* title, const char* first, const char* second, const char* third = "");

private:
    bool initialize();
    void drawLine(unsigned row, const char* text);

    static constexpr unsigned width = 128;
    static constexpr unsigned pages = 8;
    static constexpr unsigned dataPrefixSize = 1;

    lab4::i2c& bus_;
    std::uint8_t address_ = 0;
    // Prefix the page buffer with the SSD1306 I2C data control byte.
    std::uint8_t frame_[dataPrefixSize + width * pages]{};
};
}  // namespace fan

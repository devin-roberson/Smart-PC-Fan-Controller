#pragma once

#include <hal/gpio.hpp>

#include "FanController.hpp"
#include "../drivers/Ssd1306.hpp"

namespace fan {
class Display {
public:
    Display(Ssd1306& oled, lab1::input_pin& button) : oled_(oled), button_(button) {}
    void update(const Telemetry& telemetry, std::uint32_t nowMs);

private:
    bool render(const Telemetry& telemetry);

    Ssd1306& oled_;
    lab1::input_pin& button_;
    bool showingFanCurve_ = false;
    bool rawPressed_ = false;
    bool stablePressed_ = false;
    bool connected_ = false;
    std::uint32_t rawChangedAtMs_ = 0;
    std::uint32_t lastRefreshMs_ = 0;
};
}  // namespace fan

#include "Display.hpp"

#include <cmath>
#include <cstdio>

namespace fan {
namespace {
constexpr std::uint32_t buttonDebounceMs = 40;
constexpr std::uint32_t displayRefreshMs = 500;
constexpr std::uint32_t displayRetryMs = 1000;
}  // namespace

void Display::update(const Telemetry& telemetry, std::uint32_t nowMs)
{
    const bool pressed = !button_.level();  // S1 is active-low.
    if (pressed != rawPressed_) {
        rawPressed_ = pressed;
        rawChangedAtMs_ = nowMs;
    }

    const bool buttonSettled = nowMs - rawChangedAtMs_ >= buttonDebounceMs;
    const bool newPress = buttonSettled && pressed && !stablePressed_;
    if (buttonSettled) {
        stablePressed_ = pressed;
    }
    if (newPress) {
        showingFanCurve_ = !showingFanCurve_;
    }

    const auto refreshIntervalMs = connected_ ? displayRefreshMs : displayRetryMs;
    if ((connected_ && newPress) || nowMs - lastRefreshMs_ >= refreshIntervalMs) {
        lastRefreshMs_ = nowMs;
        connected_ = render(telemetry);
    }
}

bool Display::render(const Telemetry& telemetry)
{
    if (showingFanCurve_) {
        char low[16];
        char high[16];
        std::snprintf(low, sizeof low, "%dC %u%%", static_cast<int>(rampStartC), minimumDuty);
        std::snprintf(high, sizeof high, "%dC %u%%", static_cast<int>(rampEndC), maximumDuty);
        return oled_.show("FAN CURVE", low, high);
    }

    char temperature[16] = "TEMP FAULT";
    if (telemetry.temperature.valid) {
        std::snprintf(temperature, sizeof temperature, "TEMP %ldC",
                      std::lround(telemetry.temperature.celsius));
    }
    char pwm[16];
    char rpm[16];
    std::snprintf(pwm, sizeof pwm, "PWM %u%%", telemetry.duty);
    std::snprintf(rpm, sizeof rpm, "RPM %lu", static_cast<unsigned long>(telemetry.rpm));
    return oled_.show("STATUS", temperature, pwm, rpm);
}
}  // namespace fan

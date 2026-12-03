#pragma once

#include <hal/serial.hpp>

#include "../drivers/PcFan.hpp"
#include "../drivers/Thermistor.hpp"

namespace fan {
inline constexpr std::uint32_t temperatureIntervalMs = 200;
inline constexpr float rampStartC = 30.0f;
inline constexpr float rampEndC = 35.0f;
inline constexpr unsigned minimumDuty = 30;
inline constexpr unsigned maximumDuty = 100;

struct Telemetry {
    Temperature temperature{};
    unsigned duty = maximumDuty;
    std::uint32_t rpm = 0;
};

class FanController {
public:
    FanController(PcFan& fan, lab6::serial& console, std::uint32_t nowMs);
    Telemetry update(Temperature reading, std::uint32_t nowMs);

private:
    PcFan& fan_;
    lab6::serial& console_;
    const std::uint32_t startedAtMs_;
    std::uint32_t lastReportMs_;
    std::uint32_t lastPulseCount_;
    Telemetry telemetry_{};
    bool starting_ = true;
};

}  // namespace fan

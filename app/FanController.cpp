#include "FanController.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>

namespace fan {
namespace {
constexpr std::uint32_t startupMs = 1000;
constexpr std::uint32_t reportIntervalMs = 1000;

unsigned dutyForTemperature(float celsius)
{
    if (celsius <= rampStartC) {
        return minimumDuty;
    }
    if (celsius >= rampEndC) {
        return maximumDuty;
    }
    const float fraction = (celsius - rampStartC) / (rampEndC - rampStartC);
    return minimumDuty +
        static_cast<unsigned>(fraction * (maximumDuty - minimumDuty) + 0.5f);
}

void reportToConsole(lab6::serial& console, const Telemetry& telemetry)
{
    char temperature[16] = "sensor fault";
    if (telemetry.temperature.valid) {
        const long tenths = std::lround(telemetry.temperature.celsius * 10.0f);
        const long magnitude = tenths < 0 ? -tenths : tenths;
        std::snprintf(temperature, sizeof temperature, "%s%ld.%ld C",
                      tenths < 0 ? "-" : "", magnitude / 10, magnitude % 10);
    }

    char line[64];
    const int length = std::snprintf(line, sizeof line, "Temp: %s    PWM: %u%%    RPM: %lu\r\n",
                                     temperature, telemetry.duty,
                                     static_cast<unsigned long>(telemetry.rpm));
    if (length > 0) {
        const auto size = std::min(static_cast<std::size_t>(length), sizeof line - 1);
        console.write({reinterpret_cast<const std::uint8_t*>(line), size});
    }
}
}  // namespace

FanController::FanController(PcFan& fan, lab6::serial& console, std::uint32_t nowMs)
    : fan_(fan), console_(console), startedAtMs_(nowMs), lastReportMs_(nowMs), lastPulseCount_(fan.pulseCount())
{
}

Telemetry FanController::update(Temperature reading, std::uint32_t nowMs)
{
    // Once startup ends, a later tick-counter wrap cannot restart it.
    starting_ = starting_ && nowMs - startedAtMs_ < startupMs;
    telemetry_.temperature = reading;
    telemetry_.duty = starting_ || !reading.valid ? maximumDuty : dutyForTemperature(reading.celsius);
    fan_.setDuty(telemetry_.duty);

    const auto elapsedMs = nowMs - lastReportMs_;
    if (elapsedMs >= reportIntervalMs) {
        const auto pulseCount = fan_.pulseCount();
        telemetry_.rpm = PcFan::rpm(pulseCount - lastPulseCount_, elapsedMs);
        lastPulseCount_ = pulseCount;
        lastReportMs_ = nowMs;
        reportToConsole(console_, telemetry_);
    }
    return telemetry_;
}
}  // namespace fan

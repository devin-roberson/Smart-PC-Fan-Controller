#include "PcFan.hpp"

namespace fan {
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

PcFan::PcFan(lab2::pwm& pwm, lab1::edge_triggered_interrupt& tach) : pwm_(pwm)
{
    tach.configure({lab1::pin_resistor::pull_up,
                    lab1::edge_triggered_interrupt::trigger_edge::falling});
    tach.on_trigger(this);
}

void PcFan::setDuty(unsigned percent)
{
    constexpr std::uint32_t fullScaleDuty = 65535;
    const auto scaledDuty = (percent * fullScaleDuty + 50U) / 100U;
    pwm_.duty_cycle(static_cast<std::uint16_t>(scaledDuty));
}

std::uint32_t PcFan::pulseCount() const
{
    return pulses_.load(std::memory_order_relaxed);
}

std::uint32_t PcFan::rpm(std::uint32_t pulses, std::uint32_t elapsedMs)
{
    constexpr std::uint32_t pulsesPerRevolution = 2;
    constexpr std::uint32_t millisecondsPerMinute = 60000;
    const auto scaledPulseCount = pulses * (millisecondsPerMinute / pulsesPerRevolution);
    return (scaledPulseCount + elapsedMs / 2U) / elapsedMs;
}

void PcFan::callback(bool)
{
    pulses_.fetch_add(1U, std::memory_order_relaxed);
}
}  // namespace fan

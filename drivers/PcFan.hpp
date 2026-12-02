#pragma once

#include <atomic>
#include <cstdint>
#include <hal/gpio.hpp>
#include <hal/timer.hpp>

namespace fan {
class PcFan final : private lab1::edge_triggered_callback {
public:
    PcFan(lab2::pwm& pwm, lab1::edge_triggered_interrupt& tach);
    void setDuty(unsigned percent);
    std::uint32_t pulseCount() const;
    static std::uint32_t rpm(std::uint32_t pulses, std::uint32_t elapsedMs);

private:
    void callback(bool) override;

    lab2::pwm& pwm_;
    std::atomic<std::uint32_t> pulses_{0};
};
}  // namespace fan

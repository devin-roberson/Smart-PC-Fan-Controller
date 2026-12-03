#pragma once

#include <cstdint>
#include <hal/timer.hpp>

namespace fan {
// Adapts a PWM output that drives an inverting stage, such as the NPN
// open-collector transistor on the fan's PWM pin: the transistor pulls the
// fan input low while the MCU pin is high. Callers request the duty cycle
// they want at the fan.
class InvertedPwm final : public lab2::pwm {
public:
    explicit InvertedPwm(lab2::pwm& pwm) : pwm_(pwm) {}

private:
    std::uint32_t driver_frequency() override { return pwm_.frequency(); }
    void driver_duty_cycle(std::uint16_t duty) override
    {
        constexpr std::uint16_t fullScaleDuty = 65535;
        pwm_.duty_cycle(static_cast<std::uint16_t>(fullScaleDuty - duty));
    }

    lab2::pwm& pwm_;
};
}  // namespace fan

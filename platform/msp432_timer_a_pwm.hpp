#pragma once

// Lab 2 Timer_A PWM driver, generalized from the RGB LED's fixed TA2 to any
// Timer_A module, compare channel and output pin.

#include <cstdint>

#include <hal/timer.hpp>

namespace msp432 {

class timer_a_pwm final : public lab2::pwm
{
public:
  enum class timer : std::uint8_t
  {
    a0 = 0,
    a1,
    a2,
    a3,
  };

  /// Output pin carrying TAx.channel as its primary module function, for
  /// example P2.4 for TA0.1. See the datasheet's pin function tables.
  struct output_pin
  {
    std::uint8_t port;
    std::uint8_t pin;
  };

  /// One PWM channel. Channel 0 sets the period, so p_channel is 1-4. All
  /// channels of one timer share p_frequency_hz.
  timer_a_pwm(timer p_timer,
              std::uint8_t p_channel,
              std::uint32_t p_frequency_hz,
              output_pin p_pin);

private:
  std::uint32_t driver_frequency() override;
  void driver_duty_cycle(std::uint16_t p_duty_cycle) override;

  timer m_timer;
  std::uint32_t m_frequency = 0;
  std::uint8_t m_channel = 0;
};

}  // namespace msp432

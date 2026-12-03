#pragma once

// MSP432P401R GPIO drivers for the lab1::* interfaces.
//
// output_pin      - Lab 3 register-level gpio_output, unchanged apart from
//                   taking its settings in the constructor.
// input_pin       - Lab 5 DriverLib msp432_input_pin, extended to honor the
//                   requested resistor.
// edge_interrupt  - port interrupt on any P1-P6 pin, used for the fan tach.

#include <cstdint>

#include <hal/gpio.hpp>

namespace msp432 {

class output_pin final : public lab1::output_pin
{
public:
  output_pin(std::uint8_t p_port, std::uint8_t p_pin, settings const& p_settings = {});

private:
  bool driver_configure(settings const& p_settings) override;
  void driver_level(bool p_high) override;
  bool driver_level() override;

  std::uint8_t m_port;
  std::uint8_t m_pin;
};

class input_pin final : public lab1::input_pin
{
public:
  input_pin(std::uint8_t p_port, std::uint8_t p_pin, settings const& p_settings = {});

private:
  bool driver_configure(settings const& p_settings) override;
  bool driver_level() override;

  std::uint8_t m_port;
  std::uint16_t m_pin_mask;
};

/// Interrupt on one edge of a P1-P6 pin. The MSP432 cannot trigger on both
/// edges, so trigger_edge::both is rejected. The callback runs in the port
/// ISR and receives the pin level read right after the edge.
class edge_interrupt final : public lab1::edge_triggered_interrupt
{
public:
  edge_interrupt(std::uint8_t p_port, std::uint8_t p_pin, settings const& p_settings);

  static void handle_interrupt(std::uint8_t p_port);

private:
  bool driver_configure(settings const& p_settings) override;
  void driver_on_trigger(lab1::edge_triggered_callback* p_callback) override;

  std::uint8_t m_port;
  std::uint8_t m_pin;
};

}  // namespace msp432

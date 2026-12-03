#pragma once

// Lab 4 eUSCI_B I2C controller driver, generalized from the BMI160's fixed
// eUSCI_B0 to eUSCI_B0-B2. Changes from the lab version:
// - configure() programs the bit-rate divider from settings.clock_rate.
// - Every wait is bounded, so a missing or stuck device returns false
//   instead of hanging the calling task.

#include <cstdint>

#include <hal/i2c.hpp>

namespace msp432 {

class i2c final : public lab4::i2c
{
public:
  /// eUSCI_B module and its SDA/SCL pins:
  /// b0 = P1.6/P1.7, b1 = P6.4/P6.5, b2 = P3.6/P3.7.
  enum class module : std::uint8_t
  {
    b0 = 0,
    b1,
    b2,
  };

  i2c(module p_module, settings const& p_settings = {});

private:
  bool driver_configure(settings const& p_settings) override;
  bool driver_transaction(std::uint8_t p_address,
                          std::span<std::uint8_t const> p_data_out,
                          std::span<std::uint8_t> p_data_in) override;

  bool wait_for_flag(std::uint16_t p_flag);
  bool wait_for_control_clear(std::uint16_t p_bit);
  bool finish(bool p_success);

  module m_module;
};

}  // namespace msp432

#pragma once

// Lab 5 eUSCI_A UART driver, generalized from the J1 header's fixed eUSCI_A2
// to also drive eUSCI_A0, which the LaunchPad routes to the XDS110's
// "Application/User UART" COM port.
//
// Transmit is polled. Receive is interrupt driven into a circular buffer.

#include <array>
#include <cstddef>
#include <cstdint>

#include <hal/serial.hpp>

namespace msp432 {

class serial final : public lab6::serial
{
public:
  /// a0 = P1.2 RX / P1.3 TX (XDS110 USB COM port),
  /// a2 = P3.2 RX / P3.3 TX (J1.3 / J1.4).
  enum class module : std::uint8_t
  {
    a0 = 0,
    a2,
  };

  static constexpr std::size_t buffer_size = 256;

  /// p_smclk_hz is the SMCLK frequency the baud divider is computed from.
  serial(module p_module, std::uint32_t p_smclk_hz, settings const& p_settings);
  ~serial();
  serial(serial const&) = delete;
  serial& operator=(serial const&) = delete;

  [[nodiscard]] bool ready() const;
  static void handle_interrupt(module p_module);

private:
  bool driver_configure(settings const& p_settings) override;
  void driver_write(std::span<std::uint8_t const> p_data) override;
  std::span<std::uint8_t const> driver_receive_buffer() override;
  std::size_t driver_receive_cursor() override;
  void store_received(std::uint8_t p_byte);

  inline static std::array<serial*, 2> m_owners{};
  module m_module;
  std::uint32_t m_smclk_hz;
  std::array<std::uint8_t, buffer_size> m_buffer{};
  std::size_t volatile m_cursor = 0;
};

}  // namespace msp432

#pragma once

// Lab 5 ADC14 + DMA driver, generalized from the TMP36's fixed A14 input and
// 2.5 V reference to any analog input and either reference.
//
// The ADC14 converts the input repeatedly into MEM0 and DMA channel 7 copies
// each result into the caller's buffer. The calling task sleeps on a task
// notification until the DMA completion interrupt wakes it, so read() must
// be called from a FreeRTOS task, never from main() or an ISR.

#include <cstdint>

#include <hal/adc.hpp>

namespace msp432 {

class adc final : public lab5::adc16_stream
{
public:
  enum class reference : std::uint8_t
  {
    /// AVCC (3.3 V). Use for ratiometric sensors such as resistor dividers.
    avcc,
    /// Internal 2.5 V reference. Use for absolute-voltage sensors.
    internal_2v5,
  };

  struct settings
  {
    /// Port, pin and channel number of the analog input, for example
    /// P5.5 = A0. Datasheet Table 6-56 lists the pins.
    std::uint8_t port;
    std::uint8_t pin;
    std::uint8_t channel;
    reference voltage_reference = reference::avcc;
  };

  /// Native resolution before results are upscaled to 16 bits.
  static constexpr unsigned resolution_bits = 14;

  explicit adc(settings const& p_settings);

private:
  void driver_read(std::span<std::uint16_t> p_buffer) override;
  void transfer(std::span<std::uint16_t> p_chunk);
  void stop();
};

}  // namespace msp432

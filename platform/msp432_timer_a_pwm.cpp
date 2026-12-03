#include "msp432_timer_a_pwm.hpp"

#include <cstddef>
#include <cstdint>

#include <ti/devices/msp432p4xx/driverlib/driverlib.h>

namespace {

/// Timer_A0 base. TA1-TA3 follow at 0x400 strides. Datasheet Table 6-21.
constexpr std::uintptr_t timer_a0_base = 0x4000'0000;
constexpr std::uintptr_t timer_a_stride = 0x400;

/// SMCLK in hertz. SystemInit() leaves the DCO at 3 MHz with SMCLK = DCO / 1,
/// and nothing in this project reconfigures the Clock System.
constexpr std::uint32_t smclk_frequency = 3'000'000;

// TAxCTL fields. TRM section 17.3.1.
constexpr std::uint16_t tassel_smclk = 0b10 << 8;
constexpr std::uint16_t id_divide_1 = 0b00 << 6;
constexpr std::uint16_t mc_up = 0b01 << 4;
constexpr std::uint16_t taclr = 1 << 2;

// TAxCCTLn fields. TRM section 17.3.3.
constexpr std::uint16_t outmod_out_bit = 0b000 << 5;
constexpr std::uint16_t outmod_reset_set = 0b111 << 5;
constexpr std::uint16_t out_high = 1 << 2;

constexpr std::uint32_t full_scale = 65535;

struct timer_a_registers
{
  std::uint16_t volatile ctl;
  std::uint16_t volatile cctl[5];
  std::uint16_t volatile reserved0[2];
  std::uint16_t volatile r;
  std::uint16_t volatile ccr[5];
};

static_assert(offsetof(timer_a_registers, r) == 0x10);
static_assert(offsetof(timer_a_registers, ccr) == 0x12);

timer_a_registers* registers(msp432::timer_a_pwm::timer p_timer)
{
  auto const index = static_cast<std::uintptr_t>(p_timer);
  return reinterpret_cast<timer_a_registers*>(timer_a0_base +
                                              index * timer_a_stride);
}

}  // namespace

namespace msp432 {

timer_a_pwm::timer_a_pwm(timer p_timer,
                         std::uint8_t p_channel,
                         std::uint32_t p_frequency_hz,
                         output_pin p_pin)
  : m_timer(p_timer)
  , m_channel(p_channel)
{
  auto* const timer = registers(m_timer);

  // Hold the output low until the first duty_cycle() call.
  timer->cctl[m_channel] = outmod_out_bit;

  auto const ticks_per_cycle = smclk_frequency / p_frequency_hz;
  timer->ccr[0] = static_cast<std::uint16_t>(ticks_per_cycle - 1);
  m_frequency = smclk_frequency / ticks_per_cycle;
  timer->ctl = tassel_smclk | id_divide_1 | mc_up | taclr;

  MAP_GPIO_setAsPeripheralModuleFunctionOutputPin(
    p_pin.port,
    static_cast<std::uint16_t>(1U << p_pin.pin),
    GPIO_PRIMARY_MODULE_FUNCTION);
}

std::uint32_t timer_a_pwm::driver_frequency()
{
  return m_frequency;
}

void timer_a_pwm::driver_duty_cycle(std::uint16_t p_duty_cycle)
{
  auto* const timer = registers(m_timer);

  if (p_duty_cycle == 0) {
    timer->cctl[m_channel] = outmod_out_bit;
    return;
  }

  if (p_duty_cycle == full_scale) {
    timer->cctl[m_channel] = outmod_out_bit | out_high;
    return;
  }

  // The period is CCR0 + 1 ticks, and reset/set mode holds the output high
  // for CCRn ticks of it.
  auto const period = static_cast<std::uint32_t>(timer->ccr[0]) + 1;
  auto const ticks = (period * p_duty_cycle + full_scale / 2) / full_scale;

  timer->ccr[m_channel] = static_cast<std::uint16_t>(ticks);
  timer->cctl[m_channel] = outmod_reset_set;
}

}  // namespace msp432

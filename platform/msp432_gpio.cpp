#include "msp432_gpio.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

#include <ti/devices/msp432p4xx/driverlib/driverlib.h>

namespace {

// ---------------------------------------------------------------------------
// Lab 3 register-level port access.
// ---------------------------------------------------------------------------

/// Port module base address. Datasheet Table 6-21: P1/P2 share the first
/// 0x20-byte block, P3/P4 the next, and so on. Odd ports are the low byte.
constexpr std::uintptr_t port_base = 0x4000'4C00;
constexpr std::uintptr_t block_stride = 0x20;

struct port_pair_registers
{
  std::uint8_t volatile in[2];
  std::uint8_t volatile out[2];
  std::uint8_t volatile dir[2];
  std::uint8_t volatile ren[2];
  std::uint8_t volatile ds[2];
  std::uint8_t volatile sel0[2];
  std::uint8_t volatile sel1[2];
};

static_assert(offsetof(port_pair_registers, out) == 0x02);
static_assert(offsetof(port_pair_registers, dir) == 0x04);
static_assert(offsetof(port_pair_registers, sel0) == 0x0A);
static_assert(offsetof(port_pair_registers, sel1) == 0x0C);

struct pin_access
{
  port_pair_registers* registers;
  std::size_t port_index;
  std::uint8_t pin_mask;
};

pin_access resolve(std::uint8_t p_port, std::uint8_t p_pin)
{
  auto const pair = static_cast<std::uintptr_t>(p_port - 1) / 2;
  return {
    reinterpret_cast<port_pair_registers*>(port_base + (pair * block_stride)),
    static_cast<std::size_t>((p_port - 1) % 2),
    static_cast<std::uint8_t>(1 << p_pin),
  };
}

// ---------------------------------------------------------------------------
// Port interrupt bookkeeping, P1-P6 (the ports with interrupt support).
// ---------------------------------------------------------------------------

constexpr std::size_t interrupt_port_count = 6;
constexpr std::size_t pins_per_port = 8;

std::array<std::array<lab1::edge_triggered_callback*, pins_per_port>,
           interrupt_port_count>
  interrupt_callbacks{};

constexpr std::array<std::uint32_t, interrupt_port_count> port_interrupts{
  INT_PORT1, INT_PORT2, INT_PORT3, INT_PORT4, INT_PORT5, INT_PORT6,
};

std::uint16_t to_mask(std::uint8_t p_pin)
{
  return static_cast<std::uint16_t>(1U << p_pin);
}

bool apply_input_resistor(std::uint8_t p_port,
                          std::uint16_t p_mask,
                          lab1::pin_resistor p_resistor)
{
  switch (p_resistor) {
    case lab1::pin_resistor::none:
      MAP_GPIO_setAsInputPin(p_port, p_mask);
      return true;
    case lab1::pin_resistor::pull_up:
      MAP_GPIO_setAsInputPinWithPullUpResistor(p_port, p_mask);
      return true;
    case lab1::pin_resistor::pull_down:
      MAP_GPIO_setAsInputPinWithPullDownResistor(p_port, p_mask);
      return true;
  }
  return false;
}

}  // namespace

namespace msp432 {

// ---------------------------------------------------------------------------
// output_pin (Lab 3)
// ---------------------------------------------------------------------------

output_pin::output_pin(std::uint8_t p_port,
                       std::uint8_t p_pin,
                       settings const& p_settings)
  : m_port(p_port)
  , m_pin(p_pin)
{
  driver_level(false);
  driver_configure(p_settings);
}

bool output_pin::driver_configure(settings const& p_settings)
{
  if (p_settings.open_drain) {
    return false;
  }
  if (p_settings.resistor != lab1::pin_resistor::none) {
    return false;
  }

  auto const pin = resolve(m_port, m_pin);

  pin.registers->sel0[pin.port_index] &= static_cast<std::uint8_t>(~pin.pin_mask);
  pin.registers->sel1[pin.port_index] &= static_cast<std::uint8_t>(~pin.pin_mask);
  pin.registers->dir[pin.port_index] |= pin.pin_mask;

  return true;
}

void output_pin::driver_level(bool p_high)
{
  auto const pin = resolve(m_port, m_pin);

  if (p_high) {
    pin.registers->out[pin.port_index] |= pin.pin_mask;
  } else {
    pin.registers->out[pin.port_index] &= static_cast<std::uint8_t>(~pin.pin_mask);
  }
}

bool output_pin::driver_level()
{
  auto const pin = resolve(m_port, m_pin);
  return (pin.registers->in[pin.port_index] & pin.pin_mask) != 0;
}

// ---------------------------------------------------------------------------
// input_pin (Lab 5)
// ---------------------------------------------------------------------------

input_pin::input_pin(std::uint8_t p_port,
                     std::uint8_t p_pin,
                     settings const& p_settings)
  : m_port(p_port)
  , m_pin_mask(to_mask(p_pin))
{
  driver_configure(p_settings);
}

bool input_pin::driver_configure(settings const& p_settings)
{
  return apply_input_resistor(m_port, m_pin_mask, p_settings.resistor);
}

bool input_pin::driver_level()
{
  return MAP_GPIO_getInputPinValue(m_port, m_pin_mask) == GPIO_INPUT_PIN_HIGH;
}

// ---------------------------------------------------------------------------
// edge_interrupt
// ---------------------------------------------------------------------------

edge_interrupt::edge_interrupt(std::uint8_t p_port,
                               std::uint8_t p_pin,
                               settings const& p_settings)
  : m_port(p_port)
  , m_pin(p_pin)
{
  driver_configure(p_settings);
}

bool edge_interrupt::driver_configure(settings const& p_settings)
{
  if (m_port < 1 || m_port > interrupt_port_count || m_pin >= pins_per_port) {
    return false;
  }

  std::uint8_t edge = GPIO_LOW_TO_HIGH_TRANSITION;
  switch (p_settings.trigger) {
    case trigger_edge::rising:
      edge = GPIO_LOW_TO_HIGH_TRANSITION;
      break;
    case trigger_edge::falling:
      edge = GPIO_HIGH_TO_LOW_TRANSITION;
      break;
    case trigger_edge::both:
      return false;
  }

  auto const mask = to_mask(m_pin);
  if (!apply_input_resistor(m_port, mask, p_settings.resistor)) {
    return false;
  }
  // Changing the edge select can set the flag, so clear it afterwards.
  MAP_GPIO_interruptEdgeSelect(m_port, mask, edge);
  MAP_GPIO_clearInterruptFlag(m_port, mask);
  return true;
}

void edge_interrupt::driver_on_trigger(lab1::edge_triggered_callback* p_callback)
{
  auto const mask = to_mask(m_pin);
  auto const index = static_cast<std::size_t>(m_port - 1);

  MAP_GPIO_disableInterrupt(m_port, mask);
  interrupt_callbacks[index][m_pin] = p_callback;
  MAP_GPIO_clearInterruptFlag(m_port, mask);
  if (p_callback != nullptr) {
    MAP_GPIO_enableInterrupt(m_port, mask);
    MAP_Interrupt_enableInterrupt(port_interrupts[index]);
  }
}

void edge_interrupt::handle_interrupt(std::uint8_t p_port)
{
  auto const pending = MAP_GPIO_getEnabledInterruptStatus(p_port);
  MAP_GPIO_clearInterruptFlag(p_port, pending);

  auto const& callbacks = interrupt_callbacks[p_port - 1];
  for (std::uint8_t pin = 0; pin < pins_per_port; ++pin) {
    auto const mask = to_mask(pin);
    if ((pending & mask) != 0 && callbacks[pin] != nullptr) {
      callbacks[pin]->callback(MAP_GPIO_getInputPinValue(p_port, mask) ==
                               GPIO_INPUT_PIN_HIGH);
    }
  }
}

}  // namespace msp432

extern "C" void PORT1_IRQHandler()
{
  msp432::edge_interrupt::handle_interrupt(GPIO_PORT_P1);
}
extern "C" void PORT2_IRQHandler()
{
  msp432::edge_interrupt::handle_interrupt(GPIO_PORT_P2);
}
extern "C" void PORT3_IRQHandler()
{
  msp432::edge_interrupt::handle_interrupt(GPIO_PORT_P3);
}
extern "C" void PORT4_IRQHandler()
{
  msp432::edge_interrupt::handle_interrupt(GPIO_PORT_P4);
}
extern "C" void PORT5_IRQHandler()
{
  msp432::edge_interrupt::handle_interrupt(GPIO_PORT_P5);
}
extern "C" void PORT6_IRQHandler()
{
  msp432::edge_interrupt::handle_interrupt(GPIO_PORT_P6);
}

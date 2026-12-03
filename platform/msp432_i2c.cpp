#include "msp432_i2c.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

#include <ti/devices/msp432p4xx/driverlib/driverlib.h>

namespace {

/// eUSCI_B0 base. B1-B3 follow at 0x400 strides. Datasheet Table 6-21.
constexpr std::uintptr_t eusci_b0_base = 0x4000'2000;
constexpr std::uintptr_t eusci_stride = 0x400;

/// SMCLK in hertz, left at 3 MHz by SystemInit().
constexpr std::uint32_t smclk_frequency = 3'000'000;

/// Upper bound on status polls per wait. One byte at 100 kHz is about 270
/// CPU cycles, so this is several byte times even at the slowest rate.
constexpr std::uint32_t poll_limit = 20'000;

struct eusci_b_registers
{
  std::uint16_t volatile ctlw0;
  std::uint16_t volatile ctlw1;
  std::uint16_t volatile reserved0;
  std::uint16_t volatile brw;
  std::uint16_t volatile statw;
  std::uint16_t volatile tbcnt;
  std::uint16_t volatile rxbuf;
  std::uint16_t volatile txbuf;
  std::uint16_t volatile reserved1[2];
  std::uint16_t volatile i2coa0;
  std::uint16_t volatile i2coa1;
  std::uint16_t volatile i2coa2;
  std::uint16_t volatile i2coa3;
  std::uint16_t volatile addrx;
  std::uint16_t volatile addmask;
  std::uint16_t volatile i2csa;
  std::uint16_t volatile reserved2[4];
  std::uint16_t volatile ie;
  std::uint16_t volatile ifg;
  std::uint16_t volatile iv;
};

static_assert(offsetof(eusci_b_registers, brw) == 0x06);
static_assert(offsetof(eusci_b_registers, rxbuf) == 0x0C);
static_assert(offsetof(eusci_b_registers, txbuf) == 0x0E);
static_assert(offsetof(eusci_b_registers, i2csa) == 0x20);
static_assert(offsetof(eusci_b_registers, ifg) == 0x2C);

// UCBxCTLW0 fields. TRM section 26.4.1.
constexpr std::uint16_t uc_mst = 1 << 11;
constexpr std::uint16_t uc_mode_i2c = 0b11 << 9;
constexpr std::uint16_t uc_sync = 1 << 8;
constexpr std::uint16_t uc_ssel_smclk = 0b11 << 6;
constexpr std::uint16_t uc_tr = 1 << 4;
constexpr std::uint16_t uc_txstp = 1 << 2;
constexpr std::uint16_t uc_txstt = 1 << 1;
constexpr std::uint16_t uc_swrst = 1 << 0;

// UCBxIFG fields. TRM section 26.4.17.
constexpr std::uint16_t uc_nackifg = 1 << 5;
constexpr std::uint16_t uc_alifg = 1 << 4;
constexpr std::uint16_t uc_txifg0 = 1 << 1;
constexpr std::uint16_t uc_rxifg0 = 1 << 0;
constexpr std::uint16_t bus_errors = uc_nackifg | uc_alifg;

struct pin_pair
{
  std::uint8_t port;
  std::uint16_t pins;
};

constexpr std::array<pin_pair, 3> module_pins{ {
  { GPIO_PORT_P1, GPIO_PIN6 | GPIO_PIN7 },
  { GPIO_PORT_P6, GPIO_PIN4 | GPIO_PIN5 },
  { GPIO_PORT_P3, GPIO_PIN6 | GPIO_PIN7 },
} };

eusci_b_registers* registers(msp432::i2c::module p_module)
{
  auto const index = static_cast<std::uintptr_t>(p_module);
  return reinterpret_cast<eusci_b_registers*>(eusci_b0_base +
                                              index * eusci_stride);
}

}  // namespace

namespace msp432 {

i2c::i2c(module p_module, settings const& p_settings)
  : m_module(p_module)
{
  driver_configure(p_settings);
}

bool i2c::driver_configure(settings const& p_settings)
{
  if (p_settings.clock_rate == 0 || p_settings.clock_rate > 400'000) {
    return false;
  }

  auto* const bus = registers(m_module);
  auto const& pins = module_pins[static_cast<std::size_t>(m_module)];

  bus->ctlw0 = uc_swrst;
  bus->ctlw0 = uc_swrst | uc_mst | uc_mode_i2c | uc_sync | uc_ssel_smclk;
  // Round the divider up so the bus never runs faster than requested.
  bus->brw = static_cast<std::uint16_t>(
    (smclk_frequency + p_settings.clock_rate - 1) / p_settings.clock_rate);
  MAP_GPIO_setAsPeripheralModuleFunctionInputPin(
    pins.port, pins.pins, GPIO_PRIMARY_MODULE_FUNCTION);
  bus->ctlw0 &= static_cast<std::uint16_t>(~uc_swrst);
  return true;
}

bool i2c::wait_for_flag(std::uint16_t p_flag)
{
  auto* const bus = registers(m_module);
  for (std::uint32_t poll = 0; poll < poll_limit; ++poll) {
    if ((bus->ifg & bus_errors) != 0) {
      return false;
    }
    if ((bus->ifg & p_flag) != 0) {
      return true;
    }
  }
  return false;
}

bool i2c::wait_for_control_clear(std::uint16_t p_bit)
{
  auto* const bus = registers(m_module);
  for (std::uint32_t poll = 0; poll < poll_limit; ++poll) {
    if ((bus->ifg & bus_errors) != 0) {
      return false;
    }
    if ((bus->ctlw0 & p_bit) == 0) {
      return true;
    }
  }
  return false;
}

/// Send STOP, wait for it to go out, and recover the module if it is stuck.
bool i2c::finish(bool p_success)
{
  auto* const bus = registers(m_module);

  // After a NACK the module waits for STOP; clear the error so the wait
  // below can see TXSTP clear.
  bus->ifg &= static_cast<std::uint16_t>(~bus_errors);
  bus->ctlw0 |= uc_txstp;

  bool stopped = false;
  for (std::uint32_t poll = 0; poll < poll_limit && !stopped; ++poll) {
    stopped = (bus->ctlw0 & uc_txstp) == 0;
  }
  if (!stopped) {
    bus->ctlw0 |= uc_swrst;
    bus->ctlw0 &= static_cast<std::uint16_t>(~uc_swrst);
  }
  return p_success && stopped;
}

bool i2c::driver_transaction(std::uint8_t p_address,
                             std::span<std::uint8_t const> p_data_out,
                             std::span<std::uint8_t> p_data_in)
{
  auto* const bus = registers(m_module);

  if (p_data_out.empty() && p_data_in.empty()) {
    return false;
  }

  bus->ifg &= static_cast<std::uint16_t>(~(bus_errors | uc_txifg0 | uc_rxifg0));
  bus->i2csa = p_address;

  if (!p_data_out.empty()) {
    bus->ctlw0 |= uc_tr | uc_txstt;
    for (auto const byte : p_data_out) {
      if (!wait_for_flag(uc_txifg0)) {
        return finish(false);
      }
      bus->txbuf = byte;
    }
    // Wait for the last byte to move into the shift register.
    if (!wait_for_flag(uc_txifg0)) {
      return finish(false);
    }
  }

  if (!p_data_in.empty()) {
    // Repeated START in receive mode.
    bus->ctlw0 &= static_cast<std::uint16_t>(~uc_tr);
    bus->ctlw0 |= uc_txstt;
    if (!wait_for_control_clear(uc_txstt)) {
      return finish(false);
    }

    for (std::size_t i = 0; i < p_data_in.size(); i++) {
      // STOP must be requested while the last byte is being received.
      if (i == p_data_in.size() - 1) {
        bus->ctlw0 |= uc_txstp;
      }
      if (!wait_for_flag(uc_rxifg0)) {
        return finish(false);
      }
      p_data_in[i] = static_cast<std::uint8_t>(bus->rxbuf);
    }
    return finish(true);
  }

  return finish(true);
}

}  // namespace msp432

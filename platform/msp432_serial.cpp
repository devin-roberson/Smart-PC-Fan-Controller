#include "msp432_serial.hpp"

#include <cstdint>

#include <ti/devices/msp432p4xx/driverlib/driverlib.h>

namespace {

struct uart_hardware
{
  EUSCI_A_Type* registers;
  IRQn_Type irq;
  std::uint8_t port;
  std::uint16_t rx_pin;
  std::uint16_t tx_pin;
};

uart_hardware hardware(msp432::serial::module p_module)
{
  if (p_module == msp432::serial::module::a0) {
    return { EUSCI_A0, EUSCIA0_IRQn, GPIO_PORT_P1, GPIO_PIN2, GPIO_PIN3 };
  }
  return { EUSCI_A2, EUSCIA2_IRQn, GPIO_PORT_P3, GPIO_PIN2, GPIO_PIN3 };
}

std::size_t index(msp432::serial::module p_module)
{
  return static_cast<std::size_t>(p_module);
}

}  // namespace

namespace msp432 {

serial::serial(module p_module, std::uint32_t p_smclk_hz, settings const& p_settings)
  : m_module(p_module)
  , m_smclk_hz(p_smclk_hz)
{
  driver_configure(p_settings);
}

serial::~serial()
{
  auto const uart = hardware(m_module);
  auto const mask = __get_PRIMASK();
  __disable_irq();
  if (m_owners[index(m_module)] == this) {
    uart.registers->IE = 0;
    NVIC_DisableIRQ(uart.irq);
    NVIC_ClearPendingIRQ(uart.irq);
    uart.registers->CTLW0 |= EUSCI_A_CTLW0_SWRST;
    m_owners[index(m_module)] = nullptr;
  }
  __set_PRIMASK(mask);
}

bool serial::ready() const
{
  return m_owners[index(m_module)] == this;
}

bool serial::driver_configure(settings const& p_settings)
{
  if (p_settings.baud_rate == 0 ||
      p_settings.parity != decltype(p_settings.parity)::none ||
      p_settings.stop != settings::stop_bits::one) {
    return false;
  }

  // With 16x oversampling, BRW supplies the groups of 16 clocks and BRF the
  // remaining clocks. Reject rates whose whole-clock rounding errs over 1%.
  auto const baud_rate = p_settings.baud_rate;
  auto const clocks_per_bit =
    (std::uint64_t{ m_smclk_hz } + baud_rate / 2) / baud_rate;
  auto const prescaler = clocks_per_bit / 16;
  auto const realized_clock = clocks_per_bit * baud_rate;
  auto const clock_error = realized_clock > m_smclk_hz
                             ? realized_clock - m_smclk_hz
                             : m_smclk_hz - realized_clock;
  if (prescaler == 0 || prescaler > UINT16_MAX ||
      clock_error * 100 > realized_clock) {
    return false;
  }
  auto const modulation = ((clocks_per_bit % 16) << 4) | EUSCI_A_MCTLW_OS16;

  auto const uart = hardware(m_module);
  auto& owner = m_owners[index(m_module)];

  auto const mask = __get_PRIMASK();
  __disable_irq();
  if (owner != nullptr && owner != this) {
    __set_PRIMASK(mask);
    return false;
  }
  uart.registers->IE = 0;
  NVIC_DisableIRQ(uart.irq);
  uart.registers->CTLW0 = EUSCI_A_CTLW0_SWRST | EUSCI_A_CTLW0_SSEL__SMCLK;
  MAP_GPIO_setAsPeripheralModuleFunctionInputPin(
    uart.port, uart.rx_pin, GPIO_PRIMARY_MODULE_FUNCTION);
  MAP_GPIO_setAsPeripheralModuleFunctionOutputPin(
    uart.port, uart.tx_pin, GPIO_PRIMARY_MODULE_FUNCTION);
  uart.registers->BRW = static_cast<std::uint16_t>(prescaler);
  uart.registers->MCTLW = static_cast<std::uint16_t>(modulation);
  m_cursor = 0;
  owner = this;
  NVIC_ClearPendingIRQ(uart.irq);
  // SYNC/MODE/MSB/SEVENBIT stay clear: asynchronous, LSB first, 8 bits.
  uart.registers->CTLW0 &= ~EUSCI_A_CTLW0_SWRST;
  uart.registers->IE = EUSCI_A_IE_RXIE;
  NVIC_EnableIRQ(uart.irq);
  __set_PRIMASK(mask);
  return true;
}

void serial::driver_write(std::span<std::uint8_t const> p_data)
{
  if (!ready()) {
    return;
  }
  auto* const registers = hardware(m_module).registers;
  for (auto const byte : p_data) {
    while ((registers->IFG & EUSCI_A_IFG_TXIFG) == 0) {
    }
    registers->TXBUF = byte;
  }
}

void serial::store_received(std::uint8_t p_byte)
{
  auto const cursor = m_cursor;
  m_buffer[cursor] = p_byte;
  // Publish the data before the cursor that announces it.
  __DMB();
  m_cursor = (cursor + 1) % buffer_size;
}

void serial::handle_interrupt(module p_module)
{
  auto* const registers = hardware(p_module).registers;
  auto* const owner = m_owners[index(p_module)];
  if (owner == nullptr) {
    registers->IE &= ~EUSCI_A_IE_RXIE;
    return;
  }
  // Reading RXBUF acknowledges RXIFG. Drain any byte arriving meanwhile.
  while ((registers->IFG & EUSCI_A_IFG_RXIFG) != 0) {
    owner->store_received(static_cast<std::uint8_t>(registers->RXBUF));
  }
}

std::span<std::uint8_t const> serial::driver_receive_buffer()
{
  return { m_buffer.data(), m_buffer.size() };
}

std::size_t serial::driver_receive_cursor()
{
  auto const cursor = m_cursor;
  __DMB();
  return cursor;
}

}  // namespace msp432

extern "C" void EUSCIA0_IRQHandler()
{
  msp432::serial::handle_interrupt(msp432::serial::module::a0);
}

extern "C" void EUSCIA2_IRQHandler()
{
  msp432::serial::handle_interrupt(msp432::serial::module::a2);
}

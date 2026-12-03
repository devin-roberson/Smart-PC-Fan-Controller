// Smart PWM PC Fan for the MSP-EXP432P401R. See README.md for wiring.
//
// main() wires the MSP432 drivers from the labs (platform/) to the portable
// device drivers (drivers/) and starts the FreeRTOS tasks (rtos/).
// SystemInit() in the startup code has already stopped the watchdog and left
// MCLK and SMCLK at 3 MHz.

#include <cstdint>

#include <ti/devices/msp432p4xx/driverlib/driverlib.h>

#include "drivers/InvertedPwm.hpp"
#include "drivers/PcFan.hpp"
#include "drivers/Ssd1306.hpp"
#include "drivers/Thermistor.hpp"
#include "platform/msp432_adc.hpp"
#include "platform/msp432_gpio.hpp"
#include "platform/msp432_i2c.hpp"
#include "platform/msp432_serial.hpp"
#include "platform/msp432_timer_a_pwm.hpp"
#include "rtos/Tasks.hpp"

namespace {
constexpr std::uint32_t smclkHz = 3'000'000;
constexpr std::uint32_t consoleBaudRate = 9'600;
constexpr std::uint32_t fanPwmHz = 25'000;  // Intel 4-wire fan spec.
constexpr std::uint32_t oledClockHz = 400'000;
}  // namespace

int main()
{
    // Static storage: once the scheduler starts, main()'s stack is reused for
    // interrupts, so these objects cannot be locals.

    // Lab 5 UART on eUSCI_A0, the XDS110 Application/User UART COM port.
    static msp432::serial console(msp432::serial::module::a0, smclkHz,
                                  {.baud_rate = consoleBaudRate});

    // Lab 5 ADC14 + DMA: thermistor divider on P5.5 / A0, ratiometric to AVCC.
    static msp432::adc thermistorAdc({.port = GPIO_PORT_P5,
                                      .pin = 5,
                                      .channel = 0,
                                      .voltage_reference = msp432::adc::reference::avcc});

    // Lab 2 Timer_A PWM: TA0.1 on P2.4 drives the NPN stage on fan pin 4.
    static msp432::timer_a_pwm fanPwmPin(msp432::timer_a_pwm::timer::a0, 1, fanPwmHz,
                                         {.port = GPIO_PORT_P2, .pin = 4});
    static fan::InvertedPwm fanPwm(fanPwmPin);

    // Fan tach (pin 3, open collector) on P6.7 with the internal pull-up.
    static msp432::edge_interrupt fanTach(
        GPIO_PORT_P6, 7,
        {.resistor = lab1::pin_resistor::pull_up,
         .trigger = lab1::edge_triggered_interrupt::trigger_edge::falling});

    // Lab 4 I2C on eUSCI_B1 (P6.4 SDA, P6.5 SCL) for the SSD1306 OLED.
    static msp432::i2c oledBus(msp432::i2c::module::b1, {.clock_rate = oledClockHz});

    // Lab 3 GPIO output: LED1 (red, P1.0) heartbeat.
    static msp432::output_pin heartbeatLed(GPIO_PORT_P1, 0);

    // Lab 5 GPIO input: S1 (P1.1), active low with the internal pull-up.
    static msp432::input_pin screenButton(GPIO_PORT_P1, 1,
                                          {.resistor = lab1::pin_resistor::pull_up});

    // Portable device drivers, written only against the hal/ interfaces.
    static fan::Thermistor thermistor(thermistorAdc);
    static fan::PcFan pcFan(fanPwm, fanTach);
    static fan::Ssd1306 oled(oledBus);

    fan::startTasks({
        .thermistor = thermistor,
        .pcFan = pcFan,
        .oled = oled,
        .screenButton = screenButton,
        .heartbeatLed = heartbeatLed,
        .console = console,
    });
}

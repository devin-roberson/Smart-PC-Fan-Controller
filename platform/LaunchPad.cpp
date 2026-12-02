#include "LaunchPad.hpp"

#include <algorithm>

#include <ti/devices/msp432p4xx/inc/msp432p401r.h>

namespace {
constexpr std::uint32_t clockHz = 3000000;
constexpr std::uint32_t pwmHz = 25000;
constexpr std::uint16_t pwmPeriodTicks = clockHz / pwmHz;
constexpr std::uint16_t fullScaleDuty = 65535;
constexpr unsigned consoleBaudRate = 9600;
lab1::edge_triggered_callback* tachCallback = nullptr;
#ifndef FAN_USE_FREERTOS
volatile std::uint32_t tickMs = 0;
#endif
}

namespace board {
void initialize()
{
    WDT_A->CTL = WDT_A_CTL_PW | WDT_A_CTL_HOLD;
    CS->KEY = CS_KEY_VAL;
    CS->CTL0 = CS_CTL0_DCORSEL_1;
    CS->CTL1 = CS_CTL1_SELA__REFOCLK | CS_CTL1_SELM__DCOCLK | CS_CTL1_SELS__DCOCLK;
    CS->KEY = 0;

    // TA0.1 drives the external open-collector stage on P2.4.
    TIMER_A0->CTL = TIMER_A_CTL_CLR;
    TIMER_A0->CCR[0] = pwmPeriodTicks - 1U;
    TIMER_A0->CCTL[1] = 0;
    P2->SEL1 &= ~BIT4;
    P2->SEL0 |= BIT4;
    P2->DIR |= BIT4;
    TIMER_A0->CTL = TIMER_A_CTL_SSEL__SMCLK | TIMER_A_CTL_MC__UP | TIMER_A_CTL_CLR;

    // P5.5 connects the thermistor divider to ADC channel A0.
    P5->SEL0 |= BIT5;
    P5->SEL1 |= BIT5;
    ADC14->CTL0 = ADC14_CTL0_SHT0_4 | ADC14_CTL0_SHP | ADC14_CTL0_ON;
    ADC14->CTL1 = ADC14_CTL1_RES_3;
    ADC14->MCTL[0] = ADC14_MCTLN_INCH_0;
    ADC14->CTL0 |= ADC14_CTL0_ENC;

    // P1.2 and P1.3 connect to the XDS110 USB serial bridge.
    P1->SEL1 &= ~(BIT2 | BIT3);
    P1->SEL0 |= BIT2 | BIT3;
    EUSCI_A0->CTLW0 = EUSCI_A_CTLW0_SWRST | EUSCI_A_CTLW0_SSEL__SMCLK;
    EUSCI_A0->BRW = (clockHz + consoleBaudRate / 2U) / consoleBaudRate;
    EUSCI_A0->MCTLW = 0;
    EUSCI_A0->CTLW0 &= ~EUSCI_A_CTLW0_SWRST;

    P1->OUT &= ~BIT0;
    P1->DIR |= BIT0;  // Red LaunchPad LED.
}

void ThermistorAdc::driver_read(std::span<std::uint16_t> samples)
{
    constexpr unsigned conversionPollLimit = 10000;
    for (auto& sample : samples) {
        ADC14->CLRIFGR0 = ADC14_CLRIFGR0_CLRIFG0;
        ADC14->CTL0 |= ADC14_CTL0_SC;
        unsigned attempts = 0;
        while ((ADC14->IFGR0 & ADC14_IFGR0_IFG0) == 0U) {
            if (++attempts == conversionPollLimit) {
                // Present a rail reading to the thermistor driver on conversion failure.
                std::fill(samples.begin(), samples.end(), 0U);
                return;
            }
        }
        const auto adc = ADC14->MEM[0];
        // Repeat the high bits to fill the class interface's 16-bit sample.
        sample = static_cast<std::uint16_t>((adc << 2) | (adc >> 12));
    }
}

std::uint32_t FanPwm::driver_frequency()
{
    return pwmHz;
}

void FanPwm::driver_duty_cycle(std::uint16_t duty)
{
    if (duty == fullScaleDuty || duty == 0U) {
        // Driver off releases the fan input. Driver on holds it low.
        TIMER_A0->CCTL[1] = duty == 0U ? TIMER_A_CCTLN_OUT : 0;
        return;
    }

    const unsigned transistorOnTicks =
        (pwmPeriodTicks * (fullScaleDuty - duty) + fullScaleDuty / 2U) / fullScaleDuty;
    TIMER_A0->CCR[1] = static_cast<std::uint16_t>(transistorOnTicks);
    if ((TIMER_A0->CCTL[1] & TIMER_A_CCTLN_OUTMOD_7) != TIMER_A_CCTLN_OUTMOD_7) {
        TIMER_A0->CCTL[1] = TIMER_A_CCTLN_OUTMOD_7;
    }
}

bool FanTach::driver_configure(settings const& settings)
{
    if (settings.trigger != trigger_edge::falling ||
        settings.resistor != lab1::pin_resistor::pull_up) {
        return false;
    }
    P6->SEL0 &= ~BIT7;
    P6->SEL1 &= ~BIT7;
    P6->DIR &= ~BIT7;
    P6->OUT |= BIT7;
    P6->REN |= BIT7;
    P6->IES |= BIT7;
    return true;
}

void FanTach::driver_on_trigger(lab1::edge_triggered_callback* callback)
{
    NVIC_DisableIRQ(PORT6_IRQn);
    tachCallback = callback;
    P6->IFG &= ~BIT7;
    if (callback) {
        P6->IE |= BIT7;
        NVIC_EnableIRQ(PORT6_IRQn);
    } else {
        P6->IE &= ~BIT7;
    }
}

void writeConsole(const char* text)
{
    for (; *text; ++text) {
        while (!(EUSCI_A0->IFG & EUSCI_A_IFG_TXIFG)) {
        }
        EUSCI_A0->TXBUF = static_cast<std::uint8_t>(*text);
    }
}

void toggleHeartbeat()
{
    P1->OUT ^= BIT0;
}

#ifndef FAN_USE_FREERTOS
void startPollingClock()
{
    SysTick->LOAD = clockHz / 1000U - 1U;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk |
                    SysTick_CTRL_ENABLE_Msk;
}

std::uint32_t milliseconds()
{
    return tickMs;
}
#endif
}

#ifndef FAN_USE_FREERTOS
extern "C" void SysTick_Handler()
{
    tickMs = tickMs + 1U;
}
#endif

extern "C" void PORT6_IRQHandler()
{
    if (P6->IFG & BIT7) {
        P6->IFG &= ~BIT7;
        if (tachCallback) {
            tachCallback->callback(false);
        }
    }
}

#ifdef FAN_USE_FREERTOS
namespace {
constexpr std::uint16_t busErrors = EUSCI_B_IFG_NACKIFG | EUSCI_B_IFG_ALIFG;

bool waitForI2c(const volatile std::uint16_t& reg, std::uint16_t mask, bool set)
{
    constexpr unsigned pollLimit = 12000;
    for (unsigned attempt = 0; attempt < pollLimit; ++attempt) {
        if (EUSCI_B1->IFG & busErrors) {
            return false;
        }
        if (((reg & mask) != 0U) == set) {
            return true;
        }
    }
    return false;
}
}

namespace board {
bool UserButton::driver_configure(settings const& settings)
{
    if (settings.resistor != lab1::pin_resistor::pull_up) {
        return false;
    }
    P1->SEL0 &= ~BIT1;
    P1->SEL1 &= ~BIT1;
    P1->DIR &= ~BIT1;
    P1->OUT |= BIT1;
    P1->REN |= BIT1;
    return true;
}

bool UserButton::driver_level()
{
    return (P1->IN & BIT1) != 0U;
}

bool OledI2c::driver_configure(settings const& settings)
{
    if (settings.clock_rate < 100000U || settings.clock_rate > 400000U) {
        return false;
    }
    P6->SEL1 &= ~(BIT4 | BIT5);
    P6->SEL0 |= BIT4 | BIT5;  // P6.4 SDA, P6.5 SCL.
    EUSCI_B1->CTLW0 = EUSCI_B_CTLW0_SWRST | EUSCI_B_CTLW0_MST |
                     EUSCI_B_CTLW0_MODE_3 | EUSCI_B_CTLW0_SYNC |
                     EUSCI_B_CTLW0_SSEL__SMCLK;
    EUSCI_B1->BRW = (clockHz + settings.clock_rate - 1U) / settings.clock_rate;
    EUSCI_B1->CTLW0 &= ~EUSCI_B_CTLW0_SWRST;
    return true;
}

bool OledI2c::driver_transaction(std::uint8_t address,
                                 std::span<std::uint8_t const> out,
                                 std::span<std::uint8_t> in)
{
    // This board adapter implements the write transactions the OLED needs.
    if (out.empty() || !in.empty()) {
        return false;
    }

    EUSCI_B1->IFG &= ~busErrors;
    if (!waitForI2c(EUSCI_B1->STATW, EUSCI_B_STATW_BBUSY, false)) {
        return false;
    }
    EUSCI_B1->I2CSA = address;
    EUSCI_B1->CTLW0 |= EUSCI_B_CTLW0_TR | EUSCI_B_CTLW0_TXSTT;

    bool bytesAccepted = true;
    for (const auto byte : out) {
        if (!waitForI2c(EUSCI_B1->IFG, EUSCI_B_IFG_TXIFG0, true)) {
            bytesAccepted = false;
            break;
        }
        EUSCI_B1->TXBUF = byte;
    }
    // Wait for the last byte to leave the transmit buffer before requesting STOP.
    bytesAccepted = bytesAccepted && waitForI2c(EUSCI_B1->IFG, EUSCI_B_IFG_TXIFG0, true);

    if (!bytesAccepted) {
        EUSCI_B1->IFG &= ~busErrors;  // Allow STOP after an address NACK.
    }
    EUSCI_B1->CTLW0 |= EUSCI_B_CTLW0_TXSTP;
    const bool stopped = waitForI2c(EUSCI_B1->CTLW0, EUSCI_B_CTLW0_TXSTP, false);
    if (!stopped) {
        EUSCI_B1->CTLW0 |= EUSCI_B_CTLW0_SWRST;
        EUSCI_B1->CTLW0 &= ~EUSCI_B_CTLW0_SWRST;
    }
    return bytesAccepted && stopped && (EUSCI_B1->IFG & busErrors) == 0U;
}
}
#endif

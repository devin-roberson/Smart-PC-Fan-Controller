// Smart PWM PC Fan - MSP-EXP432P401R, bare-metal C++.
// Build with TI's MSP432P4 SDK device headers, startup file and linker script.
//
// Thermistor: 3.3 V -- 10 kOhm fixed resistor -- P5.5/A0 -- 10 kOhm NTC -- GND.
// Fan header: pin 1 GND (shared with LaunchPad), pin 2 fan-rated power,
// pin 3 tachometer unused, pin 4 PWM. For a 12 V fan use a separate 12 V supply.
// PWM stage: P2.4 to logic-level NMOS gate, drain to fan pin 4, source to GND.
// Add a 100 kOhm gate-to-ground resistor so the fan input is released at reset.

#include <cmath>
#include <cstdint>

#include <ti/devices/msp432p4xx/inc/msp432p401r.h>

namespace {
constexpr std::uint32_t clockHz = 3000000;
constexpr std::uint32_t fanPwmHz = 25000;
constexpr std::uint16_t pwmPeriodTicks = clockHz / fanPwmHz;

constexpr float dividerOhms = 10000.0f;
constexpr float ntcR25Ohms = 10000.0f;
constexpr float ntcBetaKelvin = 3950.0f;  // Match this to the thermistor datasheet.
constexpr float ntcReferenceKelvin = 25.0f + 273.15f;
constexpr float rampStartC = 30.0f;
constexpr float rampEndC = 50.0f;
constexpr unsigned minimumDuty = 30;  // Raise if the fan stalls at this setting.
constexpr unsigned maximumDuty = 100;

constexpr std::uint16_t adcFullScale = (1U << 14) - 1U;
constexpr std::uint16_t adcFaultMargin = 32;
constexpr unsigned sampleCount = 16;

void configureClocks()
{
    CS->KEY = CS_KEY_VAL;
    CS->CTL0 = CS_CTL0_DCORSEL_1;  // Nominal 3 MHz DCO.
    CS->CTL1 = CS_CTL1_SELA__REFOCLK | CS_CTL1_SELM__DCOCLK | CS_CTL1_SELS__DCOCLK;
    CS->KEY = 0;
}

void delayMs(unsigned milliseconds)
{
    // Poll at 1 ms per tick without an interrupt handler.
    SysTick->LOAD = clockHz / 1000U - 1U;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
    for (unsigned elapsed = 0; elapsed < milliseconds; ++elapsed) {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U) {
        }
    }
    SysTick->CTRL = 0;
}

void configureFanPwm()
{
    TIMER_A0->CTL = TIMER_A_CTL_CLR;
    TIMER_A0->CCR[0] = pwmPeriodTicks - 1U;
    TIMER_A0->CCTL[1] = 0;  // Gate low: fan input pulled high by the fan.
    P2->SEL1 &= ~BIT4;
    P2->SEL0 |= BIT4;        // P2.4 primary function, TA0.1.
    P2->DIR |= BIT4;
    TIMER_A0->CTL = TIMER_A_CTL_SSEL__SMCLK | TIMER_A_CTL_MC__UP | TIMER_A_CTL_CLR;
}

void setFanDuty(unsigned duty)
{
    if (duty == maximumDuty) {
        TIMER_A0->CCTL[1] = 0;  // Leave the fan input high for 100% duty.
        return;
    }

    // Reset/set makes the NMOS conduct for the complement of the fan duty.
    const unsigned gateHighTicks = (pwmPeriodTicks * (100U - duty) + 50U) / 100U;
    TIMER_A0->CCR[1] = static_cast<std::uint16_t>(gateHighTicks);
    if ((TIMER_A0->CCTL[1] & TIMER_A_CCTLN_OUTMOD_7) != TIMER_A_CCTLN_OUTMOD_7) {
        TIMER_A0->CCTL[1] = TIMER_A_CCTLN_OUTMOD_7;
    }
}

void configureThermistorAdc()
{
    P5->SEL0 |= BIT5;
    P5->SEL1 |= BIT5;  // P5.5 tertiary function, ADC A0.
    ADC14->CTL0 = ADC14_CTL0_SHT0_4 | ADC14_CTL0_SHP | ADC14_CTL0_ON;
    ADC14->CTL1 = ADC14_CTL1_RES_3;
    ADC14->MCTL[0] = ADC14_MCTLN_INCH_0;  // A0 with AVCC/AVSS reference.
    ADC14->CTL0 |= ADC14_CTL0_ENC;
}

bool readTemperature(float& temperatureC)
{
    std::uint32_t total = 0;
    for (unsigned sample = 0; sample < sampleCount; ++sample) {
        ADC14->CLRIFGR0 = ADC14_CLRIFGR0_CLRIFG0;
        ADC14->CTL0 |= ADC14_CTL0_SC;

        unsigned attempts = 0;
        while ((ADC14->IFGR0 & ADC14_IFGR0_IFG0) == 0U) {
            if (++attempts == 10000U) {
                return false;
            }
        }
        total += ADC14->MEM[0];
    }

    const float adc = static_cast<float>(total) / sampleCount;
    if (adc <= adcFaultMargin || adc >= adcFullScale - adcFaultMargin) {
        return false;
    }

    const float ntcOhms = dividerOhms * adc / (adcFullScale - adc);
    const float inverseKelvin =
        1.0f / ntcReferenceKelvin + std::log(ntcOhms / ntcR25Ohms) / ntcBetaKelvin;
    temperatureC = 1.0f / inverseKelvin - 273.15f;
    return true;
}

unsigned dutyForTemperature(float temperatureC)
{
    if (temperatureC <= rampStartC) {
        return minimumDuty;
    }
    if (temperatureC >= rampEndC) {
        return maximumDuty;
    }

    const float fraction = (temperatureC - rampStartC) / (rampEndC - rampStartC);
    return minimumDuty + static_cast<unsigned>(
        fraction * (maximumDuty - minimumDuty) + 0.5f);
}
}  // namespace

int main()
{
    WDT_A->CTL = WDT_A_CTL_PW | WDT_A_CTL_HOLD;
    configureClocks();
    configureFanPwm();
    configureThermistorAdc();

    // Give the fan a full-speed start before applying the temperature curve.
    delayMs(1000);
    while (true) {
        float temperatureC = 0.0f;
        const bool sensorOk = readTemperature(temperatureC);
        setFanDuty(sensorOk ? dutyForTemperature(temperatureC) : maximumDuty);
        delayMs(200);
    }
}

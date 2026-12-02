// Smart PWM PC Fan for the MSP-EXP432P401R. See README.md for wiring.

#include "app/FanController.hpp"
#include "platform/LaunchPad.hpp"

#ifdef FAN_USE_FREERTOS
#include "rtos/Tasks.hpp"
#endif

int main()
{
    board::initialize();
    // These devices must outlive main's stack when FreeRTOS starts.
    static board::ThermistorAdc adc;
    static board::FanPwm pwm;
    static board::FanTach tach;
    static fan::Thermistor thermistor(adc);
    static fan::PcFan pcFan(pwm, tach);

#ifdef FAN_USE_FREERTOS
    fan::startTasks(thermistor, pcFan);
#else
    board::startPollingClock();
    auto lastTemperatureMs = board::milliseconds();
    fan::FanController controller(pcFan, lastTemperatureMs);
    while (true) {
        const auto nowMs = board::milliseconds();
        if (nowMs - lastTemperatureMs >= fan::temperatureIntervalMs) {
            lastTemperatureMs = nowMs;
            controller.update(thermistor.read(), nowMs);
        }
    }
#endif
}

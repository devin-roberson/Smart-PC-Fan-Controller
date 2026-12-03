#pragma once

#include <hal/gpio.hpp>
#include <hal/serial.hpp>

#include "../drivers/PcFan.hpp"
#include "../drivers/Ssd1306.hpp"
#include "../drivers/Thermistor.hpp"

namespace fan {
// Devices the tasks use. main() owns them for the life of the program.
struct Devices {
    Thermistor& thermistor;
    PcFan& pcFan;
    Ssd1306& oled;
    lab1::input_pin& screenButton;
    lab1::output_pin& heartbeatLed;
    lab6::serial& console;
};

[[noreturn]] void startTasks(const Devices& devices);
}  // namespace fan

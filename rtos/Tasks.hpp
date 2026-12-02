#pragma once

#include "../drivers/PcFan.hpp"
#include "../drivers/Thermistor.hpp"

namespace fan {
[[noreturn]] void startTasks(Thermistor& thermistor, PcFan& fan);
}  // namespace fan

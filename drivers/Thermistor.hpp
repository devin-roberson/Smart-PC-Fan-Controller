#pragma once

#include <hal/adc.hpp>

namespace fan {
struct Temperature {
    float celsius = 0.0f;
    bool valid = false;
};

class Thermistor {
public:
    explicit Thermistor(lab5::adc16_stream& adc) : adc_(adc) {}
    Temperature read();

private:
    lab5::adc16_stream& adc_;
};
}  // namespace fan

#include "Thermistor.hpp"

#include <cmath>

namespace fan {
Temperature Thermistor::read()
{
    constexpr float dividerOhms = 10000.0f;
    constexpr float ntcR25Ohms = 10000.0f;
    constexpr float betaKelvin = 3950.0f;
    constexpr float referenceKelvin = 298.15f;
    constexpr float fullScale = 65535.0f;
    constexpr float faultMargin = 128.0f;
    constexpr unsigned sampleCount = 16;
    std::uint16_t samples[sampleCount];
    adc_.read(samples);

    std::uint32_t total = 0;
    for (const auto sample : samples) {
        total += sample;
    }
    const float averageAdc = static_cast<float>(total) / sampleCount;
    if (averageAdc <= faultMargin || averageAdc >= fullScale - faultMargin) {
        return {};
    }

    const float resistance = dividerOhms * averageAdc / (fullScale - averageAdc);
    const float inverseKelvin =
        1.0f / referenceKelvin + std::log(resistance / ntcR25Ohms) / betaKelvin;
    return {1.0f / inverseKelvin - 273.15f, true};
}
}  // namespace fan

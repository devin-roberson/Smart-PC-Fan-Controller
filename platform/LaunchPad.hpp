#pragma once

#include <hal/adc.hpp>
#include <hal/gpio.hpp>
#include <hal/i2c.hpp>
#include <hal/timer.hpp>

namespace board {
class ThermistorAdc final : public lab5::adc16_stream {
private:
    void driver_read(std::span<std::uint16_t> samples) override;
};

class FanPwm final : public lab2::pwm {
private:
    std::uint32_t driver_frequency() override;
    void driver_duty_cycle(std::uint16_t duty) override;
};

class FanTach final : public lab1::edge_triggered_interrupt {
private:
    bool driver_configure(settings const& settings) override;
    void driver_on_trigger(lab1::edge_triggered_callback* callback) override;
};

#ifdef FAN_USE_FREERTOS
class UserButton final : public lab1::input_pin {
private:
    bool driver_configure(settings const& settings) override;
    bool driver_level() override;
};

class OledI2c final : public lab4::i2c {
private:
    bool driver_configure(settings const& settings) override;
    bool driver_transaction(std::uint8_t address, std::span<std::uint8_t const> out,
                            std::span<std::uint8_t> in) override;
};
#endif

void initialize();
void writeConsole(const char* text);
void toggleHeartbeat();

#ifndef FAN_USE_FREERTOS
void startPollingClock();
std::uint32_t milliseconds();
#endif
}  // namespace board

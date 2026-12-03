#include "Tasks.hpp"

#include <cstddef>
#include <cstdint>

#include <FreeRTOS.h>
#include <queue.h>
#include <task.h>
#include <timers.h>

#include "../app/Display.hpp"
#include "../app/FanController.hpp"

namespace {
static_assert(configTICK_RATE_HZ == 1000U, "Application timestamps use milliseconds.");

constexpr auto temperatureTimeoutMs = 2U * fan::temperatureIntervalMs;
constexpr auto buttonPollMs = 20U;
constexpr auto heartbeatHalfPeriodMs = 500U;
constexpr UBaseType_t controlPriority = tskIDLE_PRIORITY + 2;
constexpr UBaseType_t displayPriority = tskIDLE_PRIORITY + 1;

// Stack depths in words. snprintf in FanControl and Display needs the most.
constexpr configSTACK_DEPTH_TYPE temperatureStackWords = 384;
constexpr configSTACK_DEPTH_TYPE fanControlStackWords = 512;
constexpr configSTACK_DEPTH_TYPE displayStackWords = 512;

struct TaskContext {
    QueueHandle_t temperatures;
    QueueHandle_t telemetry;
    fan::Devices devices;
};

// Temperature: samples the thermistor every 200 ms and sends the newest
// reading to FanControl.
void temperatureTask(void* parameter)
{
    auto& context = *static_cast<TaskContext*>(parameter);
    auto lastWake = xTaskGetTickCount();
    while (true) {
        const auto reading = context.devices.thermistor.read();
        xQueueOverwrite(context.temperatures, &reading);
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(fan::temperatureIntervalMs));
    }
}

// FanControl: turns each reading into a fan duty cycle, measures RPM, and
// sends telemetry to Display.
void fanControlTask(void* parameter)
{
    auto& context = *static_cast<TaskContext*>(parameter);
    fan::FanController controller(context.devices.pcFan, context.devices.console,
                                  xTaskGetTickCount());
    while (true) {
        // If the queue times out, the default reading requests full speed.
        fan::Temperature reading{};
        xQueueReceive(context.temperatures, &reading, pdMS_TO_TICKS(temperatureTimeoutMs));
        const auto telemetry = controller.update(reading, xTaskGetTickCount());
        xQueueOverwrite(context.telemetry, &telemetry);
    }
}

// Display: debounces S1 and draws the selected OLED screen.
void displayTask(void* parameter)
{
    auto& context = *static_cast<TaskContext*>(parameter);
    fan::Display display(context.devices.oled, context.devices.screenButton);
    fan::Telemetry telemetry{};
    auto lastWake = xTaskGetTickCount();
    while (true) {
        // Keep the last snapshot available for the next screen refresh.
        xQueuePeek(context.telemetry, &telemetry, 0);
        display.update(telemetry, xTaskGetTickCount());
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(buttonPollMs));
    }
}

void toggleHeartbeat(TimerHandle_t timer)
{
    auto& led = *static_cast<lab1::output_pin*>(pvTimerGetTimerID(timer));
    led.level(!led.level());
}

void writeConsole(lab6::serial& console, const char* text)
{
    std::size_t length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    console.write({reinterpret_cast<const std::uint8_t*>(text), length});
}
}  // namespace

namespace fan {
void startTasks(const Devices& devices)
{
    // One slot per queue so each consumer gets the latest reading.
    static TaskContext context{
        xQueueCreate(1, sizeof(Temperature)),
        xQueueCreate(1, sizeof(Telemetry)),
        devices,
    };
    const auto heartbeat = xTimerCreate("Heartbeat", pdMS_TO_TICKS(heartbeatHalfPeriodMs),
                                        pdTRUE, &devices.heartbeatLed, toggleHeartbeat);

    if (context.temperatures && context.telemetry && heartbeat &&
        xTaskCreate(temperatureTask, "Temperature", temperatureStackWords, &context,
                    controlPriority, nullptr) == pdPASS &&
        xTaskCreate(fanControlTask, "FanControl", fanControlStackWords, &context,
                    controlPriority, nullptr) == pdPASS &&
        xTaskCreate(displayTask, "Display", displayStackWords, &context,
                    displayPriority, nullptr) == pdPASS &&
        xTimerStart(heartbeat, 0) == pdPASS) {
        vTaskStartScheduler();
    }

    devices.pcFan.setDuty(maximumDuty);
    writeConsole(devices.console, "FreeRTOS startup failed\r\n");
    for (;;) {
    }
}
}  // namespace fan

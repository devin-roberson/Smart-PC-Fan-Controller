#include "Tasks.hpp"

#include <FreeRTOS.h>
#include <queue.h>
#include <task.h>
#include <timers.h>

#include "../app/Display.hpp"
#include "../app/FanController.hpp"
#include "../platform/LaunchPad.hpp"

namespace {
static_assert(configTICK_RATE_HZ == 1000U, "Application timestamps use milliseconds.");

constexpr auto temperatureTimeoutMs = 2U * fan::temperatureIntervalMs;
constexpr auto buttonPollMs = 20U;
constexpr auto heartbeatHalfPeriodMs = 500U;
constexpr UBaseType_t controlPriority = 2;
constexpr UBaseType_t displayPriority = 1;

struct TaskContext {
    QueueHandle_t temperatures;
    QueueHandle_t telemetry;
    fan::Thermistor& thermistor;
    fan::PcFan& pcFan;
};

void temperatureTask(void* parameter)
{
    auto& context = *static_cast<TaskContext*>(parameter);
    auto lastWake = xTaskGetTickCount();
    while (true) {
        const auto reading = context.thermistor.read();
        xQueueOverwrite(context.temperatures, &reading);
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(fan::temperatureIntervalMs));
    }
}

void fanControlTask(void* parameter)
{
    auto& context = *static_cast<TaskContext*>(parameter);
    fan::FanController controller(context.pcFan, xTaskGetTickCount());
    while (true) {
        // If the queue times out, the default reading requests full speed.
        fan::Temperature reading{};
        xQueueReceive(context.temperatures, &reading, pdMS_TO_TICKS(temperatureTimeoutMs));
        const auto telemetry = controller.update(reading, xTaskGetTickCount());
        xQueueOverwrite(context.telemetry, &telemetry);
    }
}

void displayTask(void* parameter)
{
    auto& context = *static_cast<TaskContext*>(parameter);
    board::UserButton button;
    static board::OledI2c bus;
    static fan::Ssd1306 oled(bus);  // Keep the framebuffer out of the task stack.
    button.configure({lab1::pin_resistor::pull_up});
    bus.configure({400000});

    fan::Display display(oled, button);
    fan::Telemetry telemetry{};
    auto lastWake = xTaskGetTickCount();
    while (true) {
        // Keep the last snapshot available for the next screen refresh.
        xQueuePeek(context.telemetry, &telemetry, 0);
        display.update(telemetry, xTaskGetTickCount());
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(buttonPollMs));
    }
}

void toggleHeartbeat(TimerHandle_t)
{
    board::toggleHeartbeat();
}
}  // namespace

namespace fan {
void startTasks(Thermistor& thermistor, PcFan& pcFan)
{
    // One slot per queue so each consumer gets the latest reading.
    static TaskContext context{
        xQueueCreate(1, sizeof(Temperature)),
        xQueueCreate(1, sizeof(Telemetry)),
        thermistor,
        pcFan,
    };
    const auto heartbeat = xTimerCreate(
        "Heartbeat", pdMS_TO_TICKS(heartbeatHalfPeriodMs), pdTRUE, nullptr, toggleHeartbeat);

    if (context.temperatures && context.telemetry && heartbeat &&
        xTaskCreate(temperatureTask, "Temperature", 256, &context, controlPriority, nullptr) == pdPASS &&
        xTaskCreate(fanControlTask, "FanControl", 512, &context, controlPriority, nullptr) == pdPASS &&
        xTaskCreate(displayTask, "Display", 512, &context, displayPriority, nullptr) == pdPASS &&
        xTimerStart(heartbeat, 0) == pdPASS) {
        vTaskStartScheduler();
    }

    pcFan.setDuty(maximumDuty);
    board::writeConsole("FreeRTOS startup failed\r\n");
    for (;;) {
    }
}
}  // namespace fan

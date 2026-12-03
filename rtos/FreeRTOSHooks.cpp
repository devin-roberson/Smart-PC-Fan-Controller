// Callbacks the shared freertos_kernel library expects the application to
// provide (see ../freertos_kernel/FreeRTOSConfig.h).

#include <cstdint>

#include <FreeRTOS.h>
#include <task.h>

// configSUPPORT_STATIC_ALLOCATION: storage for the idle and timer tasks.
extern "C" void vApplicationGetIdleTaskMemory(StaticTask_t** ppxIdleTaskTCBBuffer,
                                              StackType_t** ppxIdleTaskStackBuffer,
                                              uint32_t* pulIdleTaskStackSize)
{
    static StaticTask_t idleTaskTcb;
    static StackType_t idleTaskStack[configMINIMAL_STACK_SIZE];

    *ppxIdleTaskTCBBuffer = &idleTaskTcb;
    *ppxIdleTaskStackBuffer = idleTaskStack;
    *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}

extern "C" void vApplicationGetTimerTaskMemory(StaticTask_t** ppxTimerTaskTCBBuffer,
                                               StackType_t** ppxTimerTaskStackBuffer,
                                               uint32_t* pulTimerTaskStackSize)
{
    static StaticTask_t timerTaskTcb;
    static StackType_t timerTaskStack[configTIMER_TASK_STACK_DEPTH];

    *ppxTimerTaskTCBBuffer = &timerTaskTcb;
    *ppxTimerTaskStackBuffer = timerTaskStack;
    *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}

// configUSE_MALLOC_FAILED_HOOK and configCHECK_FOR_STACK_OVERFLOW: halt so
// the fault is visible in the debugger. The fan PWM keeps its last duty.
extern "C" void vApplicationMallocFailedHook()
{
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

extern "C" void vApplicationStackOverflowHook(TaskHandle_t, char*)
{
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

// The kernel library's tickless-idle code (TI's PowerMSP432_freertos.c) can
// call this TI Drivers function, which this project does not link. Weak, so
// a real implementation would replace it. Sleep until the next interrupt.
extern "C" __attribute__((weak)) void Power_idleFunc()
{
    __asm volatile("wfi");
}

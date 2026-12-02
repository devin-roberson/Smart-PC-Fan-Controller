#pragma once

#define configCPU_CLOCK_HZ 3000000UL
#define configTICK_RATE_HZ 1000U
#define configUSE_PREEMPTION 1
#define configUSE_16_BIT_TICKS 0
#define configMAX_PRIORITIES 4
#define configMINIMAL_STACK_SIZE 128U
#define configMAX_TASK_NAME_LEN 16
#define configUSE_IDLE_HOOK 0
#define configUSE_TICK_HOOK 0
#define configTOTAL_HEAP_SIZE (8U * 1024U)
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configUSE_TIMERS 1
#define configTIMER_TASK_PRIORITY 1
#define configTIMER_QUEUE_LENGTH 4
#define configTIMER_TASK_STACK_DEPTH 128U
#define INCLUDE_vTaskDelayUntil 1

// The tach IRQ performs a lock-free increment and calls no FreeRTOS APIs.
#define configKERNEL_INTERRUPT_PRIORITY (7U << 5)
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (1U << 5)
#define vPortSVCHandler SVC_Handler
#define xPortPendSVHandler PendSV_Handler
#define xPortSysTickHandler SysTick_Handler

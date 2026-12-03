#include "msp432_adc.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include <ti/devices/msp432p4xx/driverlib/driverlib.h>

#include <FreeRTOS.h>
#include <task.h>

namespace {

// The task asleep inside adc::read(). transfer() stores it before starting
// the DMA; DMA_INT1_IRQHandler() reads it to know which task to wake.
TaskHandle_t volatile waiting_task = nullptr;

// The DMA controller keeps each channel's settings in this table, which the
// hardware requires to sit on a 1024-byte boundary.
alignas(1024) DMA_ControlTable dma_control_table[32];

// The only DMA channel the ADC14 can trigger.
constexpr std::uint32_t adc_dma_channel = 7;

// The DMA controller moves at most this many items per transfer.
constexpr std::size_t dma_max_transfer_items = 1024;

// Bounded wait for the internal reference to settle.
constexpr std::uint32_t reference_settle_polls = 100'000;

// ADC_INPUT_A0 ... ADC_INPUT_A23 are consecutive.
std::uint32_t input_select(std::uint8_t p_channel)
{
  return ADC_INPUT_A0 + p_channel;
}

}  // namespace

namespace msp432 {

adc::adc(settings const& p_settings)
{
  MAP_GPIO_setAsPeripheralModuleFunctionInputPin(
    p_settings.port,
    static_cast<std::uint16_t>(1U << p_settings.pin),
    GPIO_TERTIARY_MODULE_FUNCTION);

  std::uint32_t voltage_reference = ADC_VREFPOS_AVCC_VREFNEG_VSS;
  if (p_settings.voltage_reference == reference::internal_2v5) {
    MAP_REF_A_setReferenceVoltage(REF_A_VREF2_5V);
    MAP_REF_A_enableReferenceVoltage();
    for (std::uint32_t tries = 0;
         tries < reference_settle_polls && (REF_A->CTL0 & REF_A_CTL0_GENRDY) == 0;
         tries++) {
    }
    voltage_reference = ADC_VREFPOS_INTBUF_VREFNEG_VSS;
  }

  // ADC clocked from MCLK (3 MHz), unsigned 14-bit results.
  MAP_ADC14_enableModule();
  MAP_ADC14_initModule(
    ADC_CLOCKSOURCE_MCLK, ADC_PREDIVIDER_1, ADC_DIVIDER_1, ADC_NOROUTE);
  MAP_ADC14_setResolution(ADC_14BIT);
  MAP_ADC14_setResultFormat(ADC_UNSIGNED_BINARY);

  // MEM0 converts the input repeatedly once triggered.
  MAP_ADC14_configureSingleSampleMode(ADC_MEM0, true);
  MAP_ADC14_configureConversionMemory(
    ADC_MEM0, voltage_reference, input_select(p_settings.channel), false);

  // 64 ADC clocks = 21 us of sample time at 3 MHz, ample for a source
  // impedance of a few kilohms.
  MAP_ADC14_setSampleHoldTime(ADC_PULSE_WIDTH_64, ADC_PULSE_WIDTH_64);
  MAP_ADC14_enableSampleTimer(ADC_AUTOMATIC_ITERATION);

  // DMA channel 7: triggered by the ADC, 16-bit items, fixed source,
  // incrementing destination, one item per trigger.
  MAP_DMA_enableModule();
  MAP_DMA_setControlBase(dma_control_table);
  MAP_DMA_assignChannel(DMA_CH7_ADC14);
  MAP_DMA_disableChannelAttribute(DMA_CH7_ADC14,
                                  UDMA_ATTR_ALTSELECT | UDMA_ATTR_USEBURST |
                                    UDMA_ATTR_HIGH_PRIORITY | UDMA_ATTR_REQMASK);
  MAP_DMA_setChannelControl(UDMA_PRI_SELECT | DMA_CH7_ADC14,
                            UDMA_SIZE_16 | UDMA_SRC_INC_NONE | UDMA_DST_INC_16 |
                              UDMA_ARB_1);

  // DMA_INT1 calls into FreeRTOS, so it must be at or below
  // configMAX_SYSCALL_INTERRUPT_PRIORITY (level 1). Level 2 is.
  MAP_DMA_assignInterrupt(DMA_INT1, adc_dma_channel);
  MAP_Interrupt_setPriority(INT_DMA_INT1, 2 << 5);
  MAP_Interrupt_enableInterrupt(INT_DMA_INT1);
}

void adc::driver_read(std::span<std::uint16_t> p_buffer)
{
  while (!p_buffer.empty()) {
    auto const chunk =
      p_buffer.first(std::min(p_buffer.size(), dma_max_transfer_items));
    transfer(chunk);
    p_buffer = p_buffer.subspan(chunk.size());
  }
}

void adc::transfer(std::span<std::uint16_t> p_chunk)
{
  // 1. Make sure nothing is left running from a previous read.
  stop();

  // 2. Point the DMA at this buffer. The channel switches itself off after
  //    every completed transfer, so it is set up again each time.
  MAP_DMA_setChannelTransfer(
    UDMA_PRI_SELECT | DMA_CH7_ADC14,
    UDMA_MODE_BASIC,
    const_cast<void*>(static_cast<void const volatile*>(&ADC14->MEM[0])),
    p_chunk.data(),
    p_chunk.size());

  // 3. Save the task to wake before the interrupt can fire.
  waiting_task = xTaskGetCurrentTaskHandle();

  // 4. Enable the DMA channel and start converting.
  MAP_DMA_enableChannel(adc_dma_channel);
  MAP_ADC14_enableConversion();
  MAP_ADC14_toggleConversionTrigger();

  // 5. Sleep until DMA_INT1_IRQHandler() reports the buffer is full.
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  waiting_task = nullptr;

  // 6. Stop converting, then upscale the 14-bit samples to 16 bits by bit
  //    duplication, so 0 stays 0 and full scale becomes 0xFFFF.
  stop();
  for (auto& sample : p_chunk) {
    sample = static_cast<std::uint16_t>((sample << (16 - resolution_bits)) |
                                        (sample >> (2 * resolution_bits - 16)));
  }
}

void adc::stop()
{
  MAP_ADC14_disableConversion();
  MAP_DMA_disableChannel(adc_dma_channel);
  while (MAP_ADC14_isBusy()) {
  }
  // Discard the last result so the next transfer cannot start stale.
  MAP_ADC14_clearInterruptFlag(ADC_INT0);
}

}  // namespace msp432

// DMA channel 7 has filled the ADC buffer: wake the task asleep in
// adc::transfer().
extern "C" void DMA_INT1_IRQHandler()
{
  BaseType_t higher_priority_task_woken = pdFALSE;

  // A finished transfer leaves the channel's mode as "stop".
  bool const transfer_done =
    MAP_DMA_getChannelMode(UDMA_PRI_SELECT | DMA_CH7_ADC14) == UDMA_MODE_STOP;
  MAP_DMA_clearInterruptFlag(adc_dma_channel);

  TaskHandle_t const task = waiting_task;
  if (transfer_done && task != nullptr) {
    vTaskNotifyGiveFromISR(task, &higher_priority_task_woken);
  }

  portYIELD_FROM_ISR(higher_priority_task_woken);
}

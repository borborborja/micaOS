#ifdef ARDUINO_ARCH_ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_attr.h>
#include <cstring>

// IDF 5.5.5 runs the lwIP thread destructor on the idle task or on a
// transient helper for vTaskDeleteWithCaps (httpd, Pocket TLS). Its 1084
// bytes can run out when an interrupt lands during socket cleanup. Leave
// room on both paths without resizing application or Bluetooth tasks.
namespace {
constexpr uint32_t cleanupBytes = configMINIMAL_STACK_SIZE < 2048 ? 2048 : configMINIMAL_STACK_SIZE;
static_assert(sizeof(StackType_t)==1, "The ESP-IDF stack budget is in bytes");
}

// The scheduler calls this hook once per idle task before starting either
// core. These replace the idle stacks and TCBs normally allocated on the heap.
extern "C" void __wrap_vApplicationGetIdleTaskMemory(
    StaticTask_t **tcb, StackType_t **stack, uint32_t *bytes) {
  alignas(16) static StackType_t stacks[configNUMBER_OF_CORES][cleanupBytes];
  static StaticTask_t tasks[configNUMBER_OF_CORES];
  static unsigned next;
  configASSERT(next < configNUMBER_OF_CORES);
  *stack = stacks[next];
  *tcb = &tasks[next++];
  *bytes = cleanupBytes;
}

// Only the pinned SDK's self-delete helper. Verify its name on core upgrades.
extern "C" decltype(xTaskCreatePinnedToCore) __real_xTaskCreatePinnedToCore;
extern "C" BaseType_t IRAM_ATTR __wrap_xTaskCreatePinnedToCore(
    TaskFunction_t entry, const char *name, uint32_t bytes, void *arg,
    UBaseType_t priority, TaskHandle_t *out, BaseType_t core) {
  if (bytes == configMINIMAL_STACK_SIZE && name &&
      !strcmp(name, "prvTaskDeleteWithCapsTask")) bytes = cleanupBytes;
  return __real_xTaskCreatePinnedToCore(entry, name, bytes, arg, priority, out, core);
}
#endif

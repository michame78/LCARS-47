#include "DeskBotMemory.h"
#include <esp_heap_caps.h>
#include <stdlib.h>

static constexpr size_t PSRAM_THRESHOLD = 4096;

void *deskbotLvglAlloc(size_t size) {
  if (size >= PSRAM_THRESHOLD) {
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
  }
  void *p = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (p) return p;
  return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

void *deskbotLvglRealloc(void *ptr, size_t size) {
  if (!ptr) return deskbotLvglAlloc(size);
  if (size == 0) {
    free(ptr);
    return nullptr;
  }
  if (size >= PSRAM_THRESHOLD) {
    void *p = heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) return p;
  }
  return heap_caps_realloc(ptr, size, MALLOC_CAP_8BIT);
}

void deskbotLvglFree(void *ptr) {
  if (ptr) free(ptr);
}

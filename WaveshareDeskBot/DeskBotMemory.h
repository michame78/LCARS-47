#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *deskbotLvglAlloc(size_t size);
void *deskbotLvglRealloc(void *ptr, size_t size);
void deskbotLvglFree(void *ptr);

#ifdef __cplusplus
}
#endif

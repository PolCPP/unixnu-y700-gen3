#pragma once
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
#define scnprintf snprintf
static inline void absolutetime_to_nanoseconds(uint64_t t, uint64_t *ns) { *ns = t; }
#endif

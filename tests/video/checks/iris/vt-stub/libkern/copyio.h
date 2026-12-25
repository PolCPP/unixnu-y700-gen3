/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#pragma once
#include <string.h>
static inline int copyin(uint64_t from, void *to, size_t n) { memcpy(to, reinterpret_cast<const void *>(uintptr_t(from)), n); return 0; }
static inline int copyout(const void *from, uint64_t to, size_t n) { memcpy(reinterpret_cast<void *>(uintptr_t(to)), from, n); return 0; }

#ifndef PICO_STDLIB_H
#define PICO_STDLIB_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t absolute_time_t;

void stdio_init_all(void);
uint64_t time_us_64(void);
void sleep_us(uint64_t us);
void sleep_ms(uint32_t ms);

static inline absolute_time_t get_absolute_time(void) {
    return time_us_64();
}

static inline uint32_t to_ms_since_boot(absolute_time_t t) {
    return (uint32_t)(t / 1000ULL);
}

static inline void tight_loop_contents(void) {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
    __builtin_ia32_pause();
#endif
}

#ifdef __cplusplus
}
#endif

#endif // PICO_STDLIB_H


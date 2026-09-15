//
// Created by stefan on 3/20/26.
//

#ifndef CLOX_COMMON_H
#define CLOX_COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// #define DEBUG_TRACE_EXECUTION
// #define DEBUG_PRINT_CODE
#define DEBUG_STRESS_GC
//#define DEBUG_LOG_GC
#define NAN_BOXING

#define UINT24_COUNT ((UINT16_MAX << 8) | UINT8_MAX)
#define UINT16_COUNT UINT16_MAX
#define UINT8_COUNT (UINT8_MAX + 1)

#endif //CLOX_COMMON_H

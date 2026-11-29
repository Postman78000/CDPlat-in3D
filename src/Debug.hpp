#ifndef DEBUG_HPP
#define DEBUG_HPP

#include <cstdio>
#include "runtime_log.h"

#ifdef DEBUG
    #define DEBUG_PRINT(fmt, ...) runtime_log::verboseEnvf("[DEBUG] " fmt, ##__VA_ARGS__)
#else
    #define DEBUG_PRINT(fmt, ...) do {} while(0)
#endif

// INFO_PRINT is runtime-verbose only.
#define INFO_PRINT(fmt, ...) runtime_log::verboseEnvf(fmt, ##__VA_ARGS__)

// Errors are always routed to runtime log file.
#define ERROR_PRINT(fmt, ...) runtime_log::errorf("[ERROR] " fmt, ##__VA_ARGS__)

#endif // DEBUG_HPP

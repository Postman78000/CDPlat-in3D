#pragma once

#include <iostream>
#include <string>

#ifdef DEBUG_ENABLED

/*
#define DEBUG_LOG(msg) \
    std::cout << "[DEBUG] " << msg << std::endl

#define DEBUG_LOG_VAR(var_name, var_value) \
    std::cout << "[DEBUG] " << var_name << " = " << var_value << std::endl

#define DEBUG_ERROR(msg) \
    std::cerr << "[ERROR] " << msg << std::endl

#define DEBUG_WARNING(msg) \
    std::cerr << "[WARNING] " << msg << std::endl

#define DEBUG_INFO(msg) \
    std::cout << "[INFO] " << msg << std::endl
*/

#define DEBUG_LOG(msg) do {} while(0)
#define DEBUG_LOG_VAR(var_name, var_value) do {} while(0)
#define DEBUG_ERROR(msg) do {} while(0)
#define DEBUG_WARNING(msg) do {} while(0)
#define DEBUG_INFO(msg) do {} while(0)

#else

#define DEBUG_LOG(msg) do {} while(0)
#define DEBUG_LOG_VAR(var_name, var_value) do {} while(0)
#define DEBUG_ERROR(msg) do {} while(0)
#define DEBUG_WARNING(msg) do {} while(0)
#define DEBUG_INFO(msg) do {} while(0)

#endif

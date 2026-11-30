#pragma once

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include "../core/platform_paths.h"
#if defined(_WIN32)
#include <process.h>
#else
#include <unistd.h>
#endif

namespace runtime_log {

inline bool isVerboseEnabled() {
    const char* value = std::getenv("CDPLAT_IN3D_VERBOSE");
    return value && value[0] != '\0' && std::strcmp(value, "0") != 0;
}

inline std::filesystem::path logFilePath() {
    return cdp::cacheDir() / "runtime.log";
}

inline std::mutex& logMutex() {
    static std::mutex mutex;
    return mutex;
}

inline void writeFileLog(const char* level, const char* message) {
    if (!message) {
        return;
    }

#if defined(_WIN32)
    FILE* file = _wfopen(logFilePath().c_str(), L"a");
#else
    FILE* file = std::fopen(logFilePath().c_str(), "a");
#endif
    if (!file) {
        return;
    }

    // Heure locale et processus : plusieurs exemplaires partagent le journal
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &seconds);
    const int process = _getpid();
#else
    localtime_r(&seconds, &local);
    const int process = static_cast<int>(getpid());
#endif
    char stamp[32] = {};
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    const int millis = static_cast<int>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() %
        1000);
    std::fprintf(file, "%s.%03d [%d] [%s] %s", stamp, millis, process, level ? level : "LOG",
                 message);
    if (std::strchr(message, '\n') == nullptr) {
        std::fputc('\n', file);
    }
    std::fclose(file);
}

inline void fileLogV(const char* level, const char* fmt, va_list args) {
    if (!fmt) {
        return;
    }

    char buffer[4096];
    const int written = std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    if (written <= 0) {
        return;
    }

    std::lock_guard<std::mutex> lock(logMutex());
    writeFileLog(level, buffer);
}

inline void errorf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fileLogV("ERROR", fmt, args);
    va_end(args);
}

inline void warningf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fileLogV("WARN", fmt, args);
    va_end(args);
}

inline void infof(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fileLogV("INFO", fmt, args);
    va_end(args);
}

inline void verbosef(bool enabled, const char* fmt, ...) {
    if (!enabled || !fmt) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
}

inline void verboseEnvf(const char* fmt, ...) {
    if (!isVerboseEnabled() || !fmt) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
}

} // namespace runtime_log

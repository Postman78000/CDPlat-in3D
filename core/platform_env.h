#pragma once

#include "platform.h"
#include <cstdlib>

namespace cdp {

inline void setEnv(const char* name, const char* value) {
#if CDP_OS_WINDOWS
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

} // namespace cdp

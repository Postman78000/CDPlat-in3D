#include "gl.h"

namespace cdp3d {

GlFunctions gl;

bool loadGl(GlResolver resolver, std::string& missing) {
#define CDP_GL_LOAD(type, name)                              \
    gl.name = reinterpret_cast<type>(resolver("gl" #name));  \
    if (!gl.name) {                                          \
        missing = "gl" #name;                                \
        return false;                                        \
    }
    CDP_GL_FUNCTIONS(CDP_GL_LOAD)
#undef CDP_GL_LOAD
    return true;
}

} // namespace cdp3d

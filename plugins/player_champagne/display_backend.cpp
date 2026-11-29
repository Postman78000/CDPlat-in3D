#include "display_backend.h"

#include "framebuffer_linux.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <chrono>
#include <cstdio>
#include "../../src/runtime_log.h"

#ifdef HAVE_SDL2_GLES
#include <SDL2/SDL.h>
#include <SDL2/SDL_opengles2.h>
#endif

namespace {

static std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

class FramebufferDisplayBackend final : public IDisplayBackend {
public:
    bool init(int preferredWidth, int preferredHeight) override {
        (void)preferredWidth;
        (void)preferredHeight;
        try {
            if (!fb_.init()) {
                return false;
            }
            return true;
        } catch (const std::exception&) {
            return false;
        }
    }

    void close() override {
        fb_.close();
    }

    void clear() override {
        fb_.clear();
    }

    void update() override {
        fb_.update();
    }

    bool isValid() const override {
        return fb_.isValid();
    }

    void blit(const std::vector<unsigned char>& buffer, int src_w, int src_h, int dest_x, int dest_y) override {
        fb_.blit(buffer, src_w, src_h, dest_x, dest_y);
    }

    int width() const override {
        return fb_.width;
    }

    int height() const override {
        return fb_.height;
    }

    const char* name() const override {
        return "framebuffer";
    }

private:
    FramebufferLinux fb_;
};

#ifdef HAVE_SDL2_GLES
class SDLGLESDisplayBackend final : public IDisplayBackend {
public:
    ~SDLGLESDisplayBackend() override {
        close();
    }

    bool init(int preferredWidth, int preferredHeight) override {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            runtime_log::errorf("SDL init failed: %s", SDL_GetError());
            return false;
        }

        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

        width_ = preferredWidth > 0 ? preferredWidth : 1024;
        height_ = preferredHeight > 0 ? preferredHeight : 600;

        window_ = SDL_CreateWindow(
            "Interface LCD (SDL2/GLES)",
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            width_,
            height_,
            SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN
        );

        // Check for fullscreen request
        const char* fullscreenEnv = std::getenv("INTERFACE_LCD_FULLSCREEN");
        if (fullscreenEnv && fullscreenEnv[0] != '\0' && std::strcmp(fullscreenEnv, "0") != 0) {
            SDL_SetWindowFullscreen(window_, SDL_WINDOW_FULLSCREEN_DESKTOP);
            fullscreen_ = true;
        }

        if (!window_) {
            runtime_log::errorf("SDL window creation failed: %s", SDL_GetError());
            close();
            return false;
        }

        glContext_ = SDL_GL_CreateContext(window_);
        if (!glContext_) {
            runtime_log::errorf("SDL GL context creation failed: %s", SDL_GetError());
            close();
            return false;
        }

        // Enable V-Sync
        SDL_GL_SetSwapInterval(1);

        if (!createPipeline()) {
            close();
            return false;
        }

        glViewport(0, 0, width_, height_);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        SDL_GL_SwapWindow(window_);
        valid_ = true;
        return true;
    }

    void close() override {
        valid_ = false;
        if (texture_ != 0) {
            glDeleteTextures(1, &texture_);
            texture_ = 0;
        }
        if (program_ != 0) {
            glDeleteProgram(program_);
            program_ = 0;
        }
        if (vbo_ != 0) {
            glDeleteBuffers(1, &vbo_);
            vbo_ = 0;
        }
        if (glContext_) {
            SDL_GL_DeleteContext(glContext_);
            glContext_ = nullptr;
        }
        if (window_) {
            SDL_DestroyWindow(window_);
            window_ = nullptr;
        }
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        SDL_Quit();
    }

    void clear() override {
        if (!valid_) {
            return;
        }
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        SDL_GL_SwapWindow(window_);
    }

    void update() override {
        if (!valid_) {
            return;
        }
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                valid_ = false;
            }
            else if (event.type == SDL_KEYDOWN) {
                switch (event.key.keysym.sym) {
                case SDLK_ESCAPE:
                    valid_ = false;
                    break;
                case SDLK_q:
                    if ((event.key.keysym.mod & KMOD_CTRL) != 0) {
                        valid_ = false;
                    }
                    break;
                case SDLK_f:
                    if (fullscreen_) {
                        SDL_SetWindowFullscreen(window_, 0);
                        fullscreen_ = false;
                    } else {
                        SDL_SetWindowFullscreen(window_, SDL_WINDOW_FULLSCREEN_DESKTOP);
                        fullscreen_ = true;
                    }
                    break;
                default:
                    break;
                }
            }
        }

        // Update FPS counter
        const auto now = std::chrono::steady_clock::now();
        frameCount_++;
        const float elapsed = std::chrono::duration<float>(now - fpsStartTime_).count();
        if (elapsed >= 1.0f) {
            currentFPS_ = static_cast<int>(frameCount_ / elapsed);
            frameCount_ = 0;
            fpsStartTime_ = now;
        }
    }

    bool isValid() const override {
        return valid_;
    }

    void blit(const std::vector<unsigned char>& buffer, int src_w, int src_h, int dest_x, int dest_y) override {
        (void)dest_x;
        (void)dest_y;
        if (!valid_) {
            return;
        }
        if (src_w <= 0 || src_h <= 0 || static_cast<int>(buffer.size()) < src_w * src_h * 4) {
            return;
        }

        const size_t expected = static_cast<size_t>(src_w) * static_cast<size_t>(src_h) * 4;
        rgbaScratch_.resize(expected);

        // Convert BGRA input buffer to RGBA texture upload format.
        for (size_t i = 0; i < expected; i += 4) {
            rgbaScratch_[i + 0] = buffer[i + 2];
            rgbaScratch_[i + 1] = buffer[i + 1];
            rgbaScratch_[i + 2] = buffer[i + 0];
            rgbaScratch_[i + 3] = buffer[i + 3];
        }

        glViewport(0, 0, width_, height_);
        glClear(GL_COLOR_BUFFER_BIT);

        glUseProgram(program_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture_);

        if (textureW_ != src_w || textureH_ != src_h) {
            textureW_ = src_w;
            textureH_ = src_h;
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, textureW_, textureH_, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaScratch_.data());
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, textureW_, textureH_, GL_RGBA, GL_UNSIGNED_BYTE, rgbaScratch_.data());
        }

        const GLint posLoc = glGetAttribLocation(program_, "aPos");
        const GLint uvLoc = glGetAttribLocation(program_, "aUV");
        glEnableVertexAttribArray(posLoc);
        glEnableVertexAttribArray(uvLoc);
        glVertexAttribPointer(posLoc, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(0));
        glVertexAttribPointer(uvLoc, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        glDisableVertexAttribArray(posLoc);
        glDisableVertexAttribArray(uvLoc);

        // Draw FPS overlay if debug is enabled
        const char* showFpsEnv = std::getenv("INTERFACE_LCD_DEBUG_FPS");
        if (showFpsEnv && showFpsEnv[0] != '\0' && std::strcmp(showFpsEnv, "0") != 0) {
            drawFPSOverlay();
        }

        SDL_GL_SwapWindow(window_);
    }

    int width() const override {
        return width_;
    }

    int height() const override {
        return height_;
    }

    const char* name() const override {
        return "sdl2";
    }

private:
    bool createPipeline() {
        static const char* vsSrc =
            "attribute vec2 aPos;\n"
            "attribute vec2 aUV;\n"
            "varying vec2 vUV;\n"
            "void main() {\n"
            "  vUV = aUV;\n"
            "  gl_Position = vec4(aPos, 0.0, 1.0);\n"
            "}\n";

        static const char* fsSrc =
            "precision mediump float;\n"
            "varying vec2 vUV;\n"
            "uniform sampler2D uTex;\n"
            "void main() {\n"
            "  gl_FragColor = texture2D(uTex, vUV);\n"
            "}\n";

        GLuint vs = compileShader(GL_VERTEX_SHADER, vsSrc);
        if (vs == 0) {
            return false;
        }
        GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsSrc);
        if (fs == 0) {
            glDeleteShader(vs);
            return false;
        }

        program_ = glCreateProgram();
        glAttachShader(program_, vs);
        glAttachShader(program_, fs);
        glLinkProgram(program_);

        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint linked = GL_FALSE;
        glGetProgramiv(program_, GL_LINK_STATUS, &linked);
        if (!linked) {
            char logBuf[512] = {0};
            GLsizei len = 0;
            glGetProgramInfoLog(program_, sizeof(logBuf), &len, logBuf);
            runtime_log::errorf("GL program link failed: %s", logBuf);
            return false;
        }

        static const float quad[] = {
            -1.0f, -1.0f, 0.0f, 1.0f,
             1.0f, -1.0f, 1.0f, 1.0f,
            -1.0f,  1.0f, 0.0f, 0.0f,
             1.0f,  1.0f, 1.0f, 0.0f
        };

        glGenBuffers(1, &vbo_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);

        glGenTextures(1, &texture_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        const GLint texLoc = glGetUniformLocation(program_, "uTex");
        glUseProgram(program_);
        glUniform1i(texLoc, 0);

        return true;
    }

    GLuint compileShader(GLenum type, const char* src) {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &src, nullptr);
        glCompileShader(shader);

        GLint compiled = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
        if (!compiled) {
            char logBuf[512] = {0};
            GLsizei len = 0;
            glGetShaderInfoLog(shader, sizeof(logBuf), &len, logBuf);
            runtime_log::errorf("GL shader compile failed: %s", logBuf);
            glDeleteShader(shader);
            return 0;
        }
        return shader;
    }

    SDL_Window* window_{nullptr};
    SDL_GLContext glContext_{nullptr};
    bool valid_{false};
    bool fullscreen_{false};
    int width_{0};
    int height_{0};
    GLuint program_{0};
    GLuint texture_{0};
    GLuint vbo_{0};
    int textureW_{0};
    int textureH_{0};
    std::vector<unsigned char> rgbaScratch_;
    int frameCount_{0};
    int currentFPS_{0};
    std::chrono::steady_clock::time_point fpsStartTime_{std::chrono::steady_clock::now()};

    void drawFPSOverlay() {
        // Log FPS to stderr for debug
        static int logCounter = 0;
        if (++logCounter >= 60) {  // Log every ~1 second at 60 FPS
            char fpsStr[32] = {0};
            std::snprintf(fpsStr, sizeof(fpsStr), "[SDL2 Backend] FPS: %d", currentFPS_);
            runtime_log::verboseEnvf("%s\n", fpsStr);
            logCounter = 0;
        }
    }
};
#endif

} // namespace

DisplayBackend::DisplayBackend() = default;

DisplayBackend::~DisplayBackend() {
    close();
}

bool DisplayBackend::init(int preferredWidth, int preferredHeight) {
    close();

    const char* rendererEnv = std::getenv("INTERFACE_LCD_RENDERER");
    const std::string requested = rendererEnv ? toLower(rendererEnv) : "framebuffer";

#ifdef HAVE_SDL2_GLES
    if (requested == "sdl2" || requested == "sdl" || requested == "gles" || requested == "opengles") {
        auto sdlBackend = std::make_unique<SDLGLESDisplayBackend>();
        if (sdlBackend->init(preferredWidth, preferredHeight)) {
            impl_ = std::move(sdlBackend);
            syncDimensions();
            return true;
        }
        runtime_log::warningf("SDL2/OpenGL ES backend init failed, fallback to framebuffer.");
    }
#else
    if (requested == "sdl2" || requested == "sdl" || requested == "gles" || requested == "opengles") {
        runtime_log::warningf("SDL2/OpenGL ES backend requested but not built; using framebuffer.");
    }
#endif

    auto framebufferBackend = std::make_unique<FramebufferDisplayBackend>();
    if (!framebufferBackend->init(preferredWidth, preferredHeight)) {
        impl_.reset();
        width = 0;
        height = 0;
        return false;
    }
    impl_ = std::move(framebufferBackend);
    syncDimensions();
    return true;
}

void DisplayBackend::close() {
    if (impl_) {
        impl_->close();
        impl_.reset();
    }
    width = 0;
    height = 0;
}

void DisplayBackend::clear() {
    if (impl_) {
        impl_->clear();
    }
}

void DisplayBackend::update() {
    if (impl_) {
        impl_->update();
    }
}

bool DisplayBackend::isValid() const {
    return impl_ && impl_->isValid();
}

void DisplayBackend::blit(const std::vector<unsigned char>& buffer, int src_w, int src_h, int dest_x, int dest_y) {
    if (impl_) {
        impl_->blit(buffer, src_w, src_h, dest_x, dest_y);
    }
}

const char* DisplayBackend::backendName() const {
    return impl_ ? impl_->name() : "none";
}

void DisplayBackend::syncDimensions() {
    if (!impl_) {
        width = 0;
        height = 0;
        return;
    }
    width = impl_->width();
    height = impl_->height();
}

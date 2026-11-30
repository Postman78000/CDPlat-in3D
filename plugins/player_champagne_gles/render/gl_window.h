#pragma once

// Fenêtre SDL3 et contexte OpenGL ES 2.0 (EGL, ou ANGLE sous Windows)

#include "gl.h"
#include "../core/surface.h"
#include "../core/texgen.h"

#include <SDL3/SDL.h>

#include <string>

namespace cdp3d {

struct WindowOptions {
    const char* title{"CDPlat-in3D"};
    int width{1024};
    int height{600};
    bool hidden{false};
    bool fullscreen{false};
    int samples{0};          // anticrénelage ; repli sans si refusé
};

class GlWindow {
public:
    GlWindow() = default;
    GlWindow(const GlWindow&) = delete;
    GlWindow& operator=(const GlWindow&) = delete;
    ~GlWindow() { destroy(); }

    // Initialise la vidéo SDL au besoin, puis charge les fonctions GL
    bool create(const WindowOptions& options, std::string& error);
    // Détruit la fenêtre et le contexte (SDL reste initialisé)
    void destroy();
    // À appeler une fois, après le dernier destroy()
    static void quit();

    SDL_Window* window() const { return window_; }
    std::string glString(GLenum name) const;
    int samples() const { return samples_; }
    void pixelSize(int& width, int& height) const;
    void swap() const { SDL_GL_SwapWindow(window_); }
    void setVsync(bool on) const { SDL_GL_SetSwapInterval(on ? 1 : 0); }
    // Image du tampon courant, première ligne en haut
    ImageData readPixels() const;

private:
    bool tryCreate(const WindowOptions& options, int samples, int depthBits, std::string& error);

    SDL_Window* window_{nullptr};
    SDL_GLContext context_{nullptr};
    int samples_{0};
};

} // namespace cdp3d

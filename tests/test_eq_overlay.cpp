// Rendu de la fenêtre de l'égaliseur pour les couleurs d'afficheur des trois appareils, en
// format standard et compact.   test_eq_overlay [--output dossier]
// Code 77 : aucun contexte OpenGL ES 2.0 (test ignoré)
#include "test_check.h"

#include "core/equalizer.h"
#include "core/platform_env.h"
#include "core/platform_paths.h"
#include "gles_core/eq_overlay.h"
#include "gles_core/gl_window.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace fs = std::filesystem;
using namespace cdp3d;
using namespace cdp;

int main(int argc, char* argv[]) {
    fs::path output;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--output") {
            output = cdp::pathFromUtf8(argv[i + 1]);
        }
    }
    // Réglages dans un dossier temporaire : ceux de l'utilisateur restent intacts
    const fs::path state = fs::temp_directory_path() / "cdplat-test-eq-overlay";
    fs::remove_all(state);
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", cdp::pathToUtf8(state).c_str());
    if (!output.empty()) {
        fs::create_directories(output);
    }

    struct Case { const char* name; glm::vec3 ink; };
    const Case cases[] = {{"cd", {0.35f, 0.75f, 1.0f}},
                          {"tuner", {1.0f, 0.62f, 0.2f}},
                          {"usb", {0.4f, 1.0f, 0.55f}}};
    struct Shape { const char* name; SceneFormat format; };
    const Shape shapes[] = {{"standard", kStandardFormat}, {"compact", kCompactFormat}, {"portrait", kPortraitFormat}};

    for (const Shape& shape : shapes) {
        GlWindow window;
        WindowOptions options;
        options.hidden = true;
        options.width = static_cast<int>(shape.format.width);
        options.height = static_cast<int>(shape.format.height);
        options.samples = 4;
        std::string error;
        if (!window.create(options, error)) {
            std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
            GlWindow::quit();
            return 77;
        }
        window.setVsync(false);
        EqOverlay overlay;
        CHECK(overlay.create(error));
        for (const Case& c : cases) {
            equalizerSettings(EqDevice::Usb).reset();
            for (int b = 0; b < kEqBands; ++b) {
                equalizerSettings(EqDevice::Usb).setGain(b, 8.0f * std::sin(b * 0.4f));
            }
            equalizerSettings(EqDevice::Usb).setEnabled(true);
            saveEqualizerToDisk(EqDevice::Usb);
            overlay.open(c.ink, EqDevice::Usb);
            const Rect col = EqOverlay::column(EqOverlay::layoutFor(shape.format), 10);
            overlay.pointerDown({col.cx(), col.cy()});
            overlay.pointerUp({col.cx(), col.cy()});
            overlay.render(Viewport::fit(options.width, options.height, shape.format), shape.format);
            gl.Finish();
            const ImageData image = window.readPixels();
            CHECK(gl.GetError() == GL_NO_ERROR);
            window.swap();
            size_t lit = 0;
            for (size_t i = 0; i < image.rgba.size(); i += 4) {
                lit += image.rgba[i] + image.rgba[i + 1] + image.rgba[i + 2] > 120 ? 1 : 0;
            }
            CHECK(lit > 500);
            std::printf("%-8s %-9s %zu pixels clairs\n", c.name, shape.name, lit);
            if (!output.empty()) {
                const std::string name = std::string("eq_") + c.name + "_" + shape.name + ".png";
                CHECK(stbi_write_png(cdp::pathToUtf8(output / name).c_str(), image.width,
                                     image.height, 4, image.rgba.data(), image.width * 4) != 0);
            }
            overlay.close();
        }
        overlay.destroy();
        window.destroy();
    }
    GlWindow::quit();
    return TEST_RESULT();
}

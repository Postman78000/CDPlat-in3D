#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#include <cstring>
#include <stdexcept>

class FramebufferLinux {
private:
    int fb_fd{-1};
    uint8_t* fb_buffer{nullptr};
    fb_var_screeninfo vinfo{};
    fb_fix_screeninfo finfo{};
    long screensize{0};

public:
    int width{0};
    int height{0};
    int bpp{32};  // 32 bits per pixel (RGBA/BGRA)

    FramebufferLinux() = default;

    ~FramebufferLinux() {
        close();
    }

    bool init(const std::string& device = "/dev/fb0") {
        // Open framebuffer device
        fb_fd = open(device.c_str(), O_RDWR);
        if (fb_fd == -1) {
            throw std::runtime_error("Cannot open framebuffer device: " + device);
        }

        // Get variable screen information
        if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &vinfo) == -1) {
            close();
            throw std::runtime_error("Cannot get variable screen info");
        }

        // Get fixed screen information
        if (ioctl(fb_fd, FBIOGET_FSCREENINFO, &finfo) == -1) {
            close();
            throw std::runtime_error("Cannot get fixed screen info");
        }

        width = vinfo.xres;
        height = vinfo.yres;
        bpp = vinfo.bits_per_pixel;

        if (bpp != 16 && bpp != 32) {
            throw std::runtime_error("Framebuffer must be 16 or 32 bpp, got " + std::to_string(bpp));
        }

        // Calculate screensize
        screensize = static_cast<long>(width) * height * (bpp / 8);

        // Map framebuffer to memory
        fb_buffer = static_cast<uint8_t*>(
            mmap(nullptr, screensize, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0)
        );

        if (fb_buffer == MAP_FAILED) {
            close();
            throw std::runtime_error("Cannot map framebuffer to memory");
        }

        // Clear framebuffer
        std::memset(fb_buffer, 0, screensize);

        return true;
    }

    void close() {
        if (fb_buffer != nullptr && fb_buffer != MAP_FAILED) {
            munmap(fb_buffer, screensize);
            fb_buffer = nullptr;
        }
        if (fb_fd != -1) {
            ::close(fb_fd);
            fb_fd = -1;
        }
    }

    void putPixel(int x, int y, uint8_t b, uint8_t g, uint8_t r, uint8_t a = 255) {
        if (x < 0 || x >= width || y < 0 || y >= height) return;
        if (fb_buffer == nullptr) return;

        long location = (x + vinfo.xoffset) * (bpp / 8) + 
                        (y + vinfo.yoffset) * finfo.line_length;

        if (bpp == 32) {
            // 32-bit RGBA format
            fb_buffer[location + 0] = b;  // Blue
            fb_buffer[location + 1] = g;  // Green
            fb_buffer[location + 2] = r;  // Red
            fb_buffer[location + 3] = a;  // Alpha
        } else if (bpp == 16) {
            // 16-bit RGB565 format
            uint16_t color565 = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
            uint16_t* ptr = reinterpret_cast<uint16_t*>(&fb_buffer[location]);
            *ptr = color565;
        }
    }

    void blit(const std::vector<unsigned char>& buffer, int src_w, int src_h, int dest_x = 0, int dest_y = 0) {
        if (fb_buffer == nullptr) return;

        for (int y = 0; y < src_h; ++y) {
            for (int x = 0; x < src_w; ++x) {
                int src_idx = (y * src_w + x) * 4;
                putPixel(dest_x + x, dest_y + y, 
                        buffer[src_idx + 0],
                        buffer[src_idx + 1],
                        buffer[src_idx + 2],
                        buffer[src_idx + 3]);
            }
        }
    }

    void clear() {
        if (fb_buffer != nullptr) {
            std::memset(fb_buffer, 0, screensize);
        }
    }

    void update() {
        // No explicit update needed for framebuffer device
    }

    bool isValid() const {
        return fb_fd != -1 && fb_buffer != nullptr && fb_buffer != MAP_FAILED;
    }

    uint8_t* getBuffer() {
        return fb_buffer;
    }

    const fb_var_screeninfo& getVarInfo() const {
        return vinfo;
    }

    const fb_fix_screeninfo& getFixInfo() const {
        return finfo;
    }
};

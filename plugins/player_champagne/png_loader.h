#pragma once

#include <string>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <png.h>

// Image struct is defined in matrix_display.h
#include "matrix_display.h"

class PNGLoader {
public:
    static Image loadPNG(const std::string& filename) {
        FILE* file = fopen(filename.c_str(), "rb");
        if (!file) {
            throw std::runtime_error("Cannot open PNG file: " + filename);
        }

        png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
        if (!png) {
            fclose(file);
            throw std::runtime_error("PNG structure creation failed");
        }

        png_infop info = png_create_info_struct(png);
        if (!info) {
            png_destroy_read_struct(&png, nullptr, nullptr);
            fclose(file);
            throw std::runtime_error("PNG info structure creation failed");
        }

        // Set up error handling
        if (setjmp(png_jmpbuf(png))) {
            png_destroy_read_struct(&png, &info, nullptr);
            fclose(file);
            throw std::runtime_error("PNG read error");
        }

        png_init_io(png, file);
        png_read_info(png, info);

        int width = png_get_image_width(png, info);
        int height = png_get_image_height(png, info);
        png_byte color_type = png_get_color_type(png, info);
        png_byte bit_depth = png_get_bit_depth(png, info);

        // Expand to RGBA
        if (bit_depth == 16)
            png_set_strip_16(png);

        if (color_type == PNG_COLOR_TYPE_PALETTE)
            png_set_palette_to_rgb(png);

        if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8)
            png_set_expand_gray_1_2_4_to_8(png);

        if (png_get_valid(png, info, PNG_INFO_tRNS))
            png_set_tRNS_to_alpha(png);

        if (color_type == PNG_COLOR_TYPE_RGB || 
            color_type == PNG_COLOR_TYPE_GRAY || 
            color_type == PNG_COLOR_TYPE_PALETTE)
            png_set_filler(png, 0xFF, PNG_FILLER_AFTER);

        if (color_type == PNG_COLOR_TYPE_GRAY || 
            color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
            png_set_gray_to_rgb(png);

        png_read_update_info(png, info);

        // Read image data
        std::vector<png_bytep> row_pointers(height);
        std::vector<png_byte> image_data(width * height * 4);

        for (int y = 0; y < height; ++y) {
            row_pointers[y] = image_data.data() + y * width * 4;
        }

        png_read_image(png, row_pointers.data());

        // Convert RGBA to BGRA
        std::vector<unsigned char> bgra_data(width * height * 4);
        for (int i = 0; i < width * height; ++i) {
            bgra_data[i * 4 + 0] = image_data[i * 4 + 2]; // B
            bgra_data[i * 4 + 1] = image_data[i * 4 + 1]; // G
            bgra_data[i * 4 + 2] = image_data[i * 4 + 0]; // R
            bgra_data[i * 4 + 3] = image_data[i * 4 + 3]; // A
        }

        png_destroy_read_struct(&png, &info, nullptr);
        fclose(file);

        Image img;
        img.w = width;
        img.h = height;
        img.bgra = std::move(bgra_data);
        return img;
    }

    // Load PNG from memory buffer
    static Image loadPNGFromMemory(const std::vector<uint8_t>& data, const std::string& debugName = "") {
        if (data.empty()) {
            throw std::runtime_error("Empty PNG data: " + debugName);
        }

        struct MemoryReader {
            const uint8_t* data;
            size_t size;
            size_t offset;
        };

        MemoryReader reader{data.data(), data.size(), 0};

        auto readCallback = [](png_structp png_ptr, png_bytep outBytes, png_size_t byteCountToRead) {
            MemoryReader* reader = static_cast<MemoryReader*>(png_get_io_ptr(png_ptr));
            if (reader->offset + byteCountToRead > reader->size) {
                png_error(png_ptr, "Read past end of PNG data");
            }
            memcpy(outBytes, reader->data + reader->offset, byteCountToRead);
            reader->offset += byteCountToRead;
        };

        png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
        if (!png) {
            throw std::runtime_error("PNG structure creation failed: " + debugName);
        }

        png_infop info = png_create_info_struct(png);
        if (!info) {
            png_destroy_read_struct(&png, nullptr, nullptr);
            throw std::runtime_error("PNG info structure creation failed: " + debugName);
        }

        if (setjmp(png_jmpbuf(png))) {
            png_destroy_read_struct(&png, &info, nullptr);
            throw std::runtime_error("PNG read error: " + debugName);
        }

        png_set_read_fn(png, &reader, readCallback);
        png_read_info(png, info);

        int width = png_get_image_width(png, info);
        int height = png_get_image_height(png, info);
        png_byte color_type = png_get_color_type(png, info);
        png_byte bit_depth = png_get_bit_depth(png, info);

        if (bit_depth == 16)
            png_set_strip_16(png);
        if (color_type == PNG_COLOR_TYPE_PALETTE)
            png_set_palette_to_rgb(png);
        if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8)
            png_set_expand_gray_1_2_4_to_8(png);
        if (png_get_valid(png, info, PNG_INFO_tRNS))
            png_set_tRNS_to_alpha(png);
        if (color_type == PNG_COLOR_TYPE_RGB || 
            color_type == PNG_COLOR_TYPE_GRAY || 
            color_type == PNG_COLOR_TYPE_PALETTE)
            png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
        if (color_type == PNG_COLOR_TYPE_GRAY || 
            color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
            png_set_gray_to_rgb(png);

        png_read_update_info(png, info);

        std::vector<png_bytep> row_pointers(height);
        std::vector<png_byte> image_data(width * height * 4);

        for (int y = 0; y < height; ++y) {
            row_pointers[y] = image_data.data() + y * width * 4;
        }

        png_read_image(png, row_pointers.data());

        std::vector<unsigned char> bgra_data(width * height * 4);
        for (int i = 0; i < width * height; ++i) {
            bgra_data[i * 4 + 0] = image_data[i * 4 + 2]; // B
            bgra_data[i * 4 + 1] = image_data[i * 4 + 1]; // G
            bgra_data[i * 4 + 2] = image_data[i * 4 + 0]; // R
            bgra_data[i * 4 + 3] = image_data[i * 4 + 3]; // A
        }

        png_destroy_read_struct(&png, &info, nullptr);

        Image img;
        img.w = width;
        img.h = height;
        img.bgra = std::move(bgra_data);
        return img;
    }
};

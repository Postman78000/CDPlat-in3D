#pragma once

// Programmes, textures et maillages OpenGL ES 2.0

#include "gl.h"
#include "../core/geometry.h"
#include "../core/surface.h"
#include "../core/texgen.h"

#include <glm/glm.hpp>

#include <map>
#include <string>

namespace cdp3d {

// Emplacements d'attributs communs à tous les programmes
constexpr GLuint kAttribPosition = 0;
constexpr GLuint kAttribNormal = 1;
constexpr GLuint kAttribUv = 2;

struct FrameStats {
    int drawCalls{0};
    int triangles{0};
};

class Program {
public:
    ~Program() { destroy(); }
    // `defines` est placé en tête des deux sources
    bool create(const char* vertex, const char* fragment, const std::string& defines,
                std::string& error);
    void destroy();
    void use() const { gl.UseProgram(id_); }

    void set(const char* name, int v) { gl.Uniform1i(location(name), v); }
    void set(const char* name, float v) { gl.Uniform1f(location(name), v); }
    void set(const char* name, const glm::vec2& v) { gl.Uniform2f(location(name), v.x, v.y); }
    void set(const char* name, const glm::vec3& v) { gl.Uniform3f(location(name), v.x, v.y, v.z); }
    void set(const char* name, const glm::vec4& v) {
        gl.Uniform4f(location(name), v.x, v.y, v.z, v.w);
    }
    void set(const char* name, const glm::mat4& m);
    void set(const char* name, const float* values, int count) {
        gl.Uniform1fv(location(name), count, values);
    }

private:
    GLint location(const char* name);

    GLuint id_{0};
    std::map<std::string, GLint> locations_;
};

class Mesh {
public:
    Mesh() = default;
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    ~Mesh() { destroy(); }

    void upload(const MeshData& data);
    void destroy();
    void draw(FrameStats& stats) const;
    int vertexCount() const { return vertices_; }
    size_t bytes() const { return bytes_; }

private:
    GLuint vertexBuffer_{0};
    GLuint indexBuffer_{0};
    GLsizei count_{0};
    int vertices_{0};
    size_t bytes_{0};
};

enum class Wrap { Clamp, Repeat };

class Texture {
public:
    Texture() = default;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    ~Texture() { destroy(); }

    // Mipmaps et répétition exigent des dimensions en puissances de 2
    void upload(int width, int height, const uint8_t* rgba, Wrap wrap, bool mipmaps);
    void upload(const ImageData& image, Wrap wrap, bool mipmaps) {
        upload(image.width, image.height, image.rgba.data(), wrap, mipmaps);
    }
    void upload(const Surface& surface) {
        upload(surface.width(), surface.height(), surface.pixels().data(), Wrap::Clamp, false);
    }
    void bind(int unit) const;
    void destroy();
    bool valid() const { return id_ != 0; }
    size_t bytes() const { return bytes_; }

private:
    GLuint id_{0};
    int width_{0};
    int height_{0};
    size_t bytes_{0};
};

} // namespace cdp3d

#include "gfx.h"

#include <glm/gtc/type_ptr.hpp>

#include <cstddef>
#include <cstring>

namespace cdp3d {

namespace {

GLuint compile(GLenum type, const char* source, const std::string& defines, std::string& error) {
    const GLuint shader = gl.CreateShader(type);
    const char* sources[2] = {defines.c_str(), source};
    gl.ShaderSource(shader, 2, sources, nullptr);
    gl.CompileShader(shader);
    GLint ok = 0;
    gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        gl.GetShaderInfoLog(shader, sizeof(log) - 1, nullptr, log);
        error = std::string(type == GL_VERTEX_SHADER ? "vertex shader : " : "fragment shader : ") +
                log;
        gl.DeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

bool Program::create(const char* vertex, const char* fragment, const std::string& defines,
                     std::string& error) {
    destroy();
    const GLuint vs = compile(GL_VERTEX_SHADER, vertex, defines, error);
    const GLuint fs = vs ? compile(GL_FRAGMENT_SHADER, fragment, defines, error) : 0;
    if (!vs || !fs) {
        if (vs) {
            gl.DeleteShader(vs);
        }
        return false;
    }
    id_ = gl.CreateProgram();
    gl.AttachShader(id_, vs);
    gl.AttachShader(id_, fs);
    gl.BindAttribLocation(id_, kAttribPosition, "aPosition");
    gl.BindAttribLocation(id_, kAttribNormal, "aNormal");
    gl.BindAttribLocation(id_, kAttribUv, "aUv");
    gl.LinkProgram(id_);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);
    GLint ok = 0;
    gl.GetProgramiv(id_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        gl.GetProgramInfoLog(id_, sizeof(log) - 1, nullptr, log);
        error = std::string("édition de liens : ") + log;
        destroy();
        return false;
    }
    return true;
}

void Program::destroy() {
    if (id_) {
        gl.DeleteProgram(id_);
        id_ = 0;
    }
    locations_.clear();
}

void Program::set(const char* name, const glm::mat4& m) {
    gl.UniformMatrix4fv(location(name), 1, GL_FALSE, glm::value_ptr(m));
}

GLint Program::location(const char* name) {
    const auto it = locations_.find(name);
    if (it != locations_.end()) {
        return it->second;
    }
    // -1 (uniforme absente de cette variante) est ignoré par glUniform*
    const GLint value = gl.GetUniformLocation(id_, name);
    locations_.emplace(name, value);
    return value;
}

void Mesh::upload(const MeshData& data) {
    destroy();
    if (data.indices.empty()) {
        return;
    }
    gl.GenBuffers(1, &vertexBuffer_);
    gl.BindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    gl.BufferData(GL_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(data.vertices.size() * sizeof(Vertex)),
                  data.vertices.data(), GL_STATIC_DRAW);
    gl.GenBuffers(1, &indexBuffer_);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer_);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(data.indices.size() * sizeof(uint16_t)),
                  data.indices.data(), GL_STATIC_DRAW);
    count_ = static_cast<GLsizei>(data.indices.size());
    vertices_ = static_cast<int>(data.vertices.size());
    bytes_ = data.vertices.size() * sizeof(Vertex) + data.indices.size() * sizeof(uint16_t);
}

void Mesh::destroy() {
    if (vertexBuffer_) {
        gl.DeleteBuffers(1, &vertexBuffer_);
        gl.DeleteBuffers(1, &indexBuffer_);
    }
    vertexBuffer_ = indexBuffer_ = 0;
    count_ = 0;
    vertices_ = 0;
    bytes_ = 0;
}

void Mesh::draw(FrameStats& stats) const {
    if (!count_) {
        return;
    }
    gl.BindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer_);
    const auto offset = [](size_t value) { return reinterpret_cast<const void*>(value); };
    gl.VertexAttribPointer(kAttribPosition, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                           offset(offsetof(Vertex, position)));
    gl.VertexAttribPointer(kAttribNormal, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                           offset(offsetof(Vertex, normal)));
    gl.VertexAttribPointer(kAttribUv, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                           offset(offsetof(Vertex, uv)));
    gl.DrawElements(GL_TRIANGLES, count_, GL_UNSIGNED_SHORT, nullptr);
    ++stats.drawCalls;
    stats.triangles += count_ / 3;
}

void Texture::upload(int width, int height, const uint8_t* rgba, Wrap wrap, bool mipmaps) {
    if (!id_) {
        gl.GenTextures(1, &id_);
    }
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_2D, id_);
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    const GLint mode = wrap == Wrap::Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, mode);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, mode);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                     mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    if (mipmaps) {
        gl.GenerateMipmap(GL_TEXTURE_2D);
    }
    width_ = width;
    height_ = height;
    bytes_ = static_cast<size_t>(width) * height * 4;
    if (mipmaps) {
        bytes_ += bytes_ / 3;
    }
}

void Texture::bind(int unit) const {
    gl.ActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    gl.BindTexture(GL_TEXTURE_2D, id_);
}

void Texture::destroy() {
    if (id_) {
        gl.DeleteTextures(1, &id_);
        id_ = 0;
    }
    bytes_ = 0;
}

} // namespace cdp3d

#include "renderer.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include <stb_image.h>

namespace {

// One triangle covering the screen; uv has its origin at the top left.
constexpr const char* kVertexShader = R"(#version 300 es
out vec2 uv;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    uv = vec2(p.x, 1.0 - p.y);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
})";

// Each rect is (x, y, width, height) of the image in screen uv; outside is black.
constexpr const char* kFragmentShader = R"(#version 300 es
precision mediump float;
in vec2 uv;
out vec4 colour;
uniform sampler2D fromImage;
uniform sampler2D toImage;
uniform vec4 fromRect;
uniform vec4 toRect;
uniform float mixAmount;

vec3 sampleIn(sampler2D image, vec4 rect) {
    if (rect.z <= 0.0) return vec3(0.0);
    vec2 p = (uv - rect.xy) / rect.zw;
    if (any(lessThan(p, vec2(0.0))) || any(greaterThan(p, vec2(1.0)))) return vec3(0.0);
    return texture(image, p).rgb;
}

void main() {
    colour = vec4(mix(sampleIn(fromImage, fromRect), sampleIn(toImage, toRect), mixAmount), 1.0);
})";

GLuint compile(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "renderer: shader error: %s\n", log);
    }
    return shader;
}

}  // namespace

Renderer::~Renderer() {
    if (context_) {
        glDeleteProgram(program_);
        glDeleteVertexArrays(1, &vertexArray_);
        SDL_GL_DestroyContext(context_);
    }
    for (SDL_Window* window : windows_) SDL_DestroyWindow(window);
}

bool Renderer::open() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);

    int count = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&count);
    std::vector<std::pair<long, SDL_DisplayID>> displays;
    for (int i = 0; i < count; ++i) {
        SDL_Rect bounds{};
        SDL_GetDisplayBounds(ids[i], &bounds);
        displays.emplace_back(static_cast<long>(bounds.w) * bounds.h, ids[i]);
    }
    SDL_free(ids);
    std::stable_sort(displays.begin(), displays.end(),
                     [](const auto& a, const auto& b) { return a.first > b.first; });
    if (displays.size() > 2) displays.resize(2);

    for (std::size_t i = 0; i < displays.size(); ++i) {
        const std::string title = "CabinetLauncher " + std::to_string(i);
        SDL_Window* window =
            SDL_CreateWindow(title.c_str(), 640, 360, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        if (!window) {
            std::fprintf(stderr, "renderer: cannot create window: %s\n", SDL_GetError());
            return false;
        }
        windows_.push_back(window);
        // The window's position chooses which display it goes fullscreen on.
        const int centred = SDL_WINDOWPOS_CENTERED_DISPLAY(displays[i].second);
        SDL_SetWindowPosition(window, centred, centred);
        SDL_SetWindowFullscreen(window, true);
        SDL_ShowWindow(window);
    }
    if (windows_.empty()) {
        std::fprintf(stderr, "renderer: no displays\n");
        return false;
    }

    context_ = SDL_GL_CreateContext(windows_[0]);
    if (!context_) {
        std::fprintf(stderr, "renderer: no OpenGL ES 3 context: %s\n", SDL_GetError());
        return false;
    }
    SDL_HideCursor();
    return buildProgram();
}

bool Renderer::buildProgram() {
    const GLuint vertex = compile(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fragment = compile(GL_FRAGMENT_SHADER, kFragmentShader);
    program_ = glCreateProgram();
    glAttachShader(program_, vertex);
    glAttachShader(program_, fragment);
    glLinkProgram(program_);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        std::fprintf(stderr, "renderer: shader link failed\n");
        return false;
    }
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "fromImage"), 0);
    glUniform1i(glGetUniformLocation(program_, "toImage"), 1);
    fromRect_ = glGetUniformLocation(program_, "fromRect");
    toRect_ = glGetUniformLocation(program_, "toRect");
    mix_ = glGetUniformLocation(program_, "mixAmount");
    glGenVertexArrays(1, &vertexArray_);
    return true;
}

Texture Renderer::load(const std::filesystem::path& image) {
    Texture texture;
    int channels = 0;
    unsigned char* pixels =
        stbi_load(image.c_str(), &texture.width, &texture.height, &channels, 4);
    if (!pixels) {
        std::fprintf(stderr, "renderer: cannot load %s: %s\n", image.c_str(), stbi_failure_reason());
        return texture;
    }
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1, &texture.id);
    glBindTexture(GL_TEXTURE_2D, texture.id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, texture.width, texture.height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    stbi_image_free(pixels);
    return texture;
}

void Renderer::draw(int screen, const Texture* from, const Texture* to, float mix,
                    Scaling scaling) {
    SDL_Window* window = windows_[screen];
    SDL_GL_MakeCurrent(window, context_);
    // Never block on one screen's vsync while the other waits to be drawn.
    SDL_GL_SetSwapInterval(0);

    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    glViewport(0, 0, width, height);

    const auto place = [&](GLint uniform, GLenum unit, const Texture* texture) {
        float x = 0, y = 0, w = 0, h = 0;
        if (texture && *texture) {
            glActiveTexture(unit);
            glBindTexture(GL_TEXTURE_2D, texture->id);
            w = h = 1;
            if (scaling == Scaling::Fit && width > 0 && height > 0) {
                const float scale = std::min(static_cast<float>(width) / texture->width,
                                             static_cast<float>(height) / texture->height);
                w = texture->width * scale / width;
                h = texture->height * scale / height;
                x = (1 - w) / 2;
                y = (1 - h) / 2;
            }
        }
        glUniform4f(uniform, x, y, w, h);
    };

    glUseProgram(program_);
    glBindVertexArray(vertexArray_);
    place(fromRect_, GL_TEXTURE0, from);
    place(toRect_, GL_TEXTURE1, to);
    glUniform1f(mix_, mix);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    SDL_GL_SwapWindow(window);
}

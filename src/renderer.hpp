#pragma once

#include <GLES3/gl3.h>
#include <SDL3/SDL.h>

#include <filesystem>
#include <utility>
#include <vector>

// An image in GPU memory. Move-only.
struct Texture {
    GLuint id = 0;
    int width = 0;
    int height = 0;

    Texture() = default;
    Texture(Texture&& other) noexcept { *this = std::move(other); }
    Texture& operator=(Texture&& other) noexcept {
        std::swap(id, other.id);
        std::swap(width, other.width);
        std::swap(height, other.height);
        return *this;
    }
    ~Texture() {
        if (id) glDeleteTextures(1, &id);
    }
    explicit operator bool() const { return id != 0; }
};

// One fullscreen window per display, all drawn with a single OpenGL ES context.
// Screen 0 is the main screen (the largest display), screen 1 the marquee.
class Renderer {
public:
    enum class Scaling { Stretch, Fit };

    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool open();
    int screenCount() const { return static_cast<int>(windows_.size()); }

    Texture load(const std::filesystem::path& image);

    // Draws a crossfade from `from` to `to` (mix 0..1).
    // Either texture may be null, which draws as black.
    void draw(int screen, const Texture* from, const Texture* to, float mix, Scaling scaling);

private:
    bool buildProgram();

    std::vector<SDL_Window*> windows_;
    SDL_GLContext context_ = nullptr;
    GLuint program_ = 0;
    GLuint vertexArray_ = 0;
    GLint fromRect_ = -1, toRect_ = -1, mix_ = -1;
};

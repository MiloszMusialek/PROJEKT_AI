#pragma once
#include <SDL3/SDL.h>
#include <imgui.h>

#include <memory>
#include <string>

#include "core/image.hpp"

namespace iso::ui {

struct Fonts {
    ImFont* text = nullptr;
    ImFont* title = nullptr;
};
Fonts applyTheme();

// An image on the graphics card.
class Texture {
public:
    Texture() = default;
    Texture(SDL_Renderer* renderer, const Image& image);
    explicit operator bool() const { return texture_ != nullptr; }
    ImTextureID id() const { return reinterpret_cast<ImTextureID>(texture_.get()); }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    struct Destroy {
        void operator()(SDL_Texture* t) const { SDL_DestroyTexture(t); }
    };
    std::unique_ptr<SDL_Texture, Destroy> texture_;
    int width_ = 0, height_ = 0;
};

void drawImage(ImDrawList* draw, const Texture& texture, ImVec2 from, ImVec2 to, bool hardPixels,
               ImVec2 uv0 = {0, 0}, ImVec2 uv1 = {1, 1});

// Draws a texture inside a box, centred. Crisp art is scaled by whole numbers when
// enlarged. Returns the scale that was used and where the image starts. Textures with
// several frames side by side show one of them.
struct Placed {
    ImVec2 origin;
    float scale = 1;
};
Placed drawFitted(ImDrawList* draw, const Texture& texture, ImVec2 from, ImVec2 to, bool crisp, int frame = 0,
                  int frames = 1);

// The frame to show now when a character slowly turns around.
int turning(int frames);

void label(const char* text);       // small grey heading above a control
void muted(const std::string& text);  // wrapped grey text
void warning(const std::string& text);
bool primaryButton(const char* text, ImVec2 size = {0, 0}, bool enabled = true);
bool button(const char* text, ImVec2 size = {0, 0}, bool enabled = true);
// Buttons in a row where one is active. Returns true when the choice changed.
bool choice(const char* id, int& current, std::initializer_list<const char*> options);
bool input(const char* id, std::string& text, float width);

void person(ImDrawList* draw, ImVec2 feet, float height);

}  // namespace iso::ui

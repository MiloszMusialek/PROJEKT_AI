#include "app/ui.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace iso::ui {
namespace {
constexpr ImVec4 grey(float v, float a = 1) { return {v, v, v * 1.02f, a}; }
}  // namespace

Fonts applyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = s.ChildRounding = s.PopupRounding = 4;
    s.FrameRounding = s.GrabRounding = s.ScrollbarRounding = 3;
    s.WindowBorderSize = s.ChildBorderSize = s.FrameBorderSize = 0;
    s.PopupBorderSize = 1;
    s.WindowPadding = {20, 20};
    s.FramePadding = {12, 8};
    s.ItemSpacing = {10, 10};
    s.ScrollbarSize = 10;
    s.GrabMinSize = 14;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = grey(0.93f);
    c[ImGuiCol_TextDisabled] = grey(0.62f);
    c[ImGuiCol_WindowBg] = grey(0.125f);
    c[ImGuiCol_ChildBg] = grey(0.125f);
    c[ImGuiCol_PopupBg] = grey(0.16f);
    c[ImGuiCol_Border] = grey(0.28f);
    c[ImGuiCol_FrameBg] = grey(0.07f);
    c[ImGuiCol_FrameBgHovered] = grey(0.09f);
    c[ImGuiCol_FrameBgActive] = grey(0.09f);
    c[ImGuiCol_Button] = grey(0.21f);
    c[ImGuiCol_ButtonHovered] = grey(0.27f);
    c[ImGuiCol_ButtonActive] = grey(0.32f);
    c[ImGuiCol_Header] = grey(0.21f);
    c[ImGuiCol_HeaderHovered] = grey(0.24f);
    c[ImGuiCol_HeaderActive] = grey(0.28f);
    c[ImGuiCol_SliderGrab] = grey(0.75f);
    c[ImGuiCol_SliderGrabActive] = grey(0.92f);
    c[ImGuiCol_CheckMark] = grey(0.92f);
    c[ImGuiCol_PlotHistogram] = grey(0.78f);
    c[ImGuiCol_ScrollbarBg] = grey(0.125f, 0);
    c[ImGuiCol_ScrollbarGrab] = grey(0.28f);
    c[ImGuiCol_ModalWindowDimBg] = {0, 0, 0, 0.55f};
    c[ImGuiCol_TextSelectedBg] = grey(0.4f);

    Fonts fonts;
    ImGuiIO& io = ImGui::GetIO();
    const char* path = "C:/Windows/Fonts/segoeui.ttf";
    const char* bold = "C:/Windows/Fonts/seguisb.ttf";
    if (std::filesystem::exists(path)) fonts.text = io.Fonts->AddFontFromFileTTF(path, 18);
    if (!fonts.text) fonts.text = io.Fonts->AddFontDefault();
    if (std::filesystem::exists(bold)) fonts.title = io.Fonts->AddFontFromFileTTF(bold, 26);
    if (!fonts.title) fonts.title = fonts.text;
    return fonts;
}

Texture::Texture(SDL_Renderer* renderer, const Image& image)
    : texture_(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, image.width(),
                                 image.height())),
      width_(image.width()),
      height_(image.height()) {
    if (!texture_) return;
    SDL_UpdateTexture(texture_.get(), nullptr, image.pixels().data(), image.width() * 4);
    SDL_SetTextureBlendMode(texture_.get(), SDL_BLENDMODE_BLEND);
}

void drawImage(ImDrawList* draw, const Texture& texture, ImVec2 from, ImVec2 to, bool hardPixels, ImVec2 uv0,
               ImVec2 uv1) {
    const ImGuiPlatformIO& io = ImGui::GetPlatformIO();
    if (hardPixels) draw->AddCallback(io.DrawCallback_SetSamplerNearest, nullptr);
    draw->AddImage(texture.id(), from, to, uv0, uv1);
    if (hardPixels) draw->AddCallback(io.DrawCallback_SetSamplerLinear, nullptr);
}

Placed drawFitted(ImDrawList* draw, const Texture& texture, ImVec2 from, ImVec2 to, bool crisp, int frame,
                  int frames) {
    if (!texture) return {};
    const float w = static_cast<float>(texture.width()) / static_cast<float>(frames), h = static_cast<float>(texture.height());
    float scale = std::min((to.x - from.x) / w, (to.y - from.y) / h);
    if (crisp && scale > 1) scale = std::floor(scale);
    if (scale <= 0) return {};
    // Skipping pixels makes shrunken art look jagged, so only enlarge with hard edges.
    const ImVec2 origin{std::floor((from.x + to.x - w * scale) / 2), std::floor((from.y + to.y - h * scale) / 2)};
    drawImage(draw, texture, origin, {origin.x + w * scale, origin.y + h * scale}, crisp && scale >= 1,
              {static_cast<float>(frame) / static_cast<float>(frames), 0},
              {static_cast<float>(frame + 1) / static_cast<float>(frames), 1});
    return {origin, scale};
}

int turning(int frames) { return frames > 1 ? static_cast<int>(ImGui::GetTime() * 3) % frames : 0; }

void label(const char* text) {
    ImGui::Dummy({0, 2});
    ImGui::TextUnformatted(text);
}

void muted(const std::string& text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

void warning(const std::string& text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.95f, 0.76f, 0.45f, 1});
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

bool primaryButton(const char* text, ImVec2 size, bool enabled) {
    ImGui::BeginDisabled(!enabled);
    ImGui::PushStyleColor(ImGuiCol_Button, grey(0.88f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, grey(0.96f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, grey(0.8f));
    ImGui::PushStyleColor(ImGuiCol_Text, grey(0.06f));
    const bool pressed = ImGui::Button(text, size);
    ImGui::PopStyleColor(4);
    ImGui::EndDisabled();
    return pressed;
}

bool button(const char* text, ImVec2 size, bool enabled) {
    ImGui::BeginDisabled(!enabled);
    const bool pressed = ImGui::Button(text, size);
    ImGui::EndDisabled();
    return pressed;
}

bool choice(const char* id, int& current, std::initializer_list<const char*> options) {
    ImGui::PushID(id);
    const int count = static_cast<int>(options.size());
    const float gap = 4, width = (ImGui::GetContentRegionAvail().x - gap * static_cast<float>(count - 1)) /
                                 static_cast<float>(count);
    bool changed = false;
    int i = 0;
    for (const char* option : options) {
        if (i) ImGui::SameLine(0, gap);
        const bool active = i == current;
        ImGui::PushStyleColor(ImGuiCol_Button, active ? grey(0.88f) : grey(0.07f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? grey(0.88f) : grey(0.18f));
        ImGui::PushStyleColor(ImGuiCol_Text, active ? grey(0.06f) : grey(0.93f));
        if (ImGui::Button(option, {width, 0}) && !active) {
            current = i;
            changed = true;
        }
        ImGui::PopStyleColor(3);
        ++i;
    }
    ImGui::PopID();
    return changed;
}

bool input(const char* id, std::string& text, float width) {
    const auto resize = [](ImGuiInputTextCallbackData* data) {
        if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
            auto* s = static_cast<std::string*>(data->UserData);
            s->resize(static_cast<std::size_t>(data->BufTextLen));
            data->Buf = s->data();
        }
        return 0;
    };
    ImGui::SetNextItemWidth(width);
    return ImGui::InputText(id, text.data(), text.capacity() + 1, ImGuiInputTextFlags_CallbackResize, resize, &text);
}

void person(ImDrawList* draw, ImVec2 feet, float height) {
    const ImU32 fill = IM_COL32(245, 245, 245, 235), edge = IM_COL32(0, 0, 0, 255);
    const float head = height * 0.075f, w = height * 0.12f;
    const ImVec2 body[] = {{feet.x - w, feet.y - height * 0.82f}, {feet.x + w, feet.y - height * 0.82f},
                           {feet.x + w * 0.75f, feet.y}, {feet.x - w * 0.75f, feet.y}};
    draw->AddConvexPolyFilled(body, 4, fill);
    draw->AddPolyline(body, 4, edge, ImDrawFlags_Closed, 1.5f);
    draw->AddCircleFilled({feet.x, feet.y - height + head}, head, fill);
    draw->AddCircle({feet.x, feet.y - height + head}, head, edge, 0, 1.5f);
}

}  // namespace iso::ui

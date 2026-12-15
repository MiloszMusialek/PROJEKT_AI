// The screens that make new sprites.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>

#include "app/app.hpp"
#include "core/tiles.hpp"
#include "pipeline/background.hpp"

namespace iso {
namespace fs = std::filesystem;
namespace {

constexpr int kLargeSprite = 1024;
constexpr float kPanel = 340;

ImU32 color(int v, int a = 255) { return IM_COL32(v, v, v, a); }

}  // namespace

bool App::header(const char* title) {
    const bool back = ui::button("Back");
    ImGui::SameLine(0, 16);
    ImGui::PushFont(fonts_.title);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    ImGui::Dummy({0, 4});
    return back;
}

void App::beginCreate(Screen screen) {
    screen_ = screen;
    selected_.clear();
    spriteName_ = screen == Screen::Building ? "Building" : screen == Screen::Object ? "World object" : "Ground tile";
    reference_ = cut_ = tile_ = Image();
    referenceTexture_ = ui::Texture();
    resultTexture_ = ui::Texture();
    tileTexture_ = ui::Texture();
    content_ = {};
    request_ = {};
    object_ = {};
    height_ = 1;
    shape_ = 0;
    doorSize_ = 1.3f;
    depth_ = 0.7f;
    facing_ = 0;
    tileChoice_ = project_->tileWidth() == 64 ? 1 : 0;
    dragging_ = false;
    result_.reset();
    const std::string key = screen == Screen::Building ? "building" : screen == Screen::Object ? "object" : "tile";
    if (tipsSeen_.insert(key).second) {
        tip_ = screen == Screen::Building
                   ? "For the best result, use a straight front view with the whole building visible. A plain "
                     "background helps. Photos taken from an angle give worse sprites."
               : screen == Screen::Object
                   ? "For the best result, use a front view of one complete object on a plain background. Choose "
                     "Round for things like barrels and trees, and Square for things with straight edges, like "
                     "crates and stalls."
                   : "For the best result, use a flat texture seen straight from above, without perspective or "
                     "strong shadows.";
        saveMemory();
    }
}

void App::leaveCreate() {
    task_.stop();
    screen_ = Screen::Library;
}

void App::loadReference(const std::string& path) {
    if (task_.running()) return;
    try {
        reference_ = loadImage(path);
    } catch (const std::exception&) {
        show("This file could not be opened as an image. Use a PNG or JPG.");
        return;
    }
    fs::path name = fs::path(path).stem();
    for (const char* extension : {".png", ".jpg", ".jpeg"})
        if (name.extension() == extension) name = name.stem();
    spriteName_ = name.string();
    if (spriteName_.size() > 40) {
        spriteName_.resize(40);
        // Do not leave half of a UTF-8 character behind.
        while (!spriteName_.empty() && (static_cast<unsigned char>(spriteName_.back()) & 0xC0) == 0x80)
            spriteName_.pop_back();
        if (!spriteName_.empty() && static_cast<unsigned char>(spriteName_.back()) >= 0xC0) spriteName_.pop_back();
    }
    result_.reset();
    if (screen_ == Screen::Tile) {
        referenceTexture_ = ui::Texture(renderer_, reference_);
        guarded([&] {
            tile_ = makeGroundTile(reference_, tileChoice_ ? 64 : 32);
            tileTexture_ = ui::Texture(renderer_, tile_);
        });
        return;
    }
    request_.door = {};
    content_ = {};
    cut_ = Image();
    referenceTexture_ = ui::Texture();
    const auto cut = std::make_shared<Image>();
    task_.start(
        [cut, image = reference_, solid = screen_ == Screen::Building](const Job& job) {
            job.step("Removing the background", 0.5);
            *cut = cutOutSubject(loadSettings(), image, solid);
        },
        [this, cut](const std::string& error) {
            if (!error.empty()) {
                if (error != Task::kCancelled) show(error);
                return;
            }
            cut_ = std::move(*cut);
            content_ = contentBox(cut_);
            referenceTexture_ = ui::Texture(renderer_, cut_);
        });
}

void App::referenceView(ImVec2 size) {
    const ImVec2 from = ImGui::GetCursorScreenPos(), to{from.x + size.x, from.y + size.y};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(from, to, color(18), 4);
    ImGui::InvisibleButton("reference", size);
    const bool hovered = ImGui::IsItemHovered();
    if (!referenceTexture_) {
        const std::string text = task_.running() ? "Removing the background..." : "Click to choose an image, or drop one here";
        const ImVec2 length = ImGui::CalcTextSize(text.c_str());
        draw->AddText({(from.x + to.x - length.x) / 2, (from.y + to.y - length.y) / 2}, color(200), text.c_str());
        if (ImGui::IsItemClicked() && !task_.running()) pick(Pick::Reference);
        return;
    }
    draw->PushClipRect(from, to, true);
    draw->AddRectFilled(from, to, color(95), 4);  // lighter, so a bad cut-out is easy to see
    const ui::Placed placed = ui::drawFitted(draw, referenceTexture_, {from.x + 16, from.y + 16}, {to.x - 16, to.y - 16}, false);
    if (screen_ == Screen::Building && !task_.running()) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const auto inImage = [&](ImVec2 p) {
            return ImVec2{std::clamp((p.x - placed.origin.x) / placed.scale, 0.0f, static_cast<float>(reference_.width())),
                          std::clamp((p.y - placed.origin.y) / placed.scale, 0.0f, static_cast<float>(reference_.height()))};
        };
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            dragging_ = true;
            dragStart_ = inImage(mouse);
        }
        if (dragging_) {
            const ImVec2 end = inImage(mouse);
            const Box box{static_cast<int>(std::min(dragStart_.x, end.x)), static_cast<int>(std::min(dragStart_.y, end.y)),
                          static_cast<int>(std::abs(end.x - dragStart_.x)), static_cast<int>(std::abs(end.y - dragStart_.y))};
            if (box.width >= 4 && box.height >= 4) request_.door = box;
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging_ = false;
        }
    }
    if (!request_.door.empty()) {
        const Box& d = request_.door;
        const ImVec2 a{placed.origin.x + static_cast<float>(d.x) * placed.scale,
                       placed.origin.y + static_cast<float>(d.y) * placed.scale};
        const ImVec2 b{a.x + static_cast<float>(d.width) * placed.scale, a.y + static_cast<float>(d.height) * placed.scale};
        draw->AddRect({a.x - 1, a.y - 1}, {b.x + 1, b.y + 1}, color(0), 0.0f, 4.0f);
        draw->AddRect(a, b, color(255), 0.0f, 2.0f);
        // The character as tall as it will be beside this door.
        const float tall = (b.y - a.y) / doorSize_;
        ui::person(draw, {b.x + tall * 0.3f, b.y}, tall);
    }
    draw->PopClipRect();
}

void App::sizePreview(const BuildingPlan& plan) {
    const ImVec2 from = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = 150;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(from, {from.x + width, from.y + height}, color(18), 4);
    ImGui::Dummy({width, height});
    const float front = static_cast<float>(plan.frontWidth), side = static_cast<float>(plan.sideWidth);
    const float wall = static_cast<float>(content_.height * plan.scale), total = front + side;
    const float s = std::min((width - 24) / total, (height - 24) / (wall + total / 2));
    const bool right = facing_ == 1;
    const ImVec2 corner{from.x + (width - total * s) / 2 + (right ? side : front) * s,
                        from.y + height - (height - (wall + total / 2) * s) / 2};
    const float l = (right ? side : front) * s, r = (right ? front : side) * s, h = wall * s;
    const auto quad = [&](ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d, int shade) {
        draw->AddQuadFilled(a, b, c, d, color(shade));
        draw->AddQuad(a, b, c, d, color(230), 1);
    };
    const ImVec2 top{corner.x, corner.y - h};
    quad(corner, {corner.x - l, corner.y - l / 2}, {corner.x - l, corner.y - l / 2 - h}, top, right ? 45 : 85);
    quad(corner, {corner.x + r, corner.y - r / 2}, {corner.x + r, corner.y - r / 2 - h}, top, right ? 85 : 45);
    quad(top, {top.x - l, top.y - l / 2}, {top.x - l + r, top.y - (l + r) / 2}, {top.x + r, top.y - r / 2}, 65);
}

void App::buildingControls() {
    ui::label("Name");
    ui::input("##sprite", spriteName_, -1);
    const bool ready = !content_.empty();
    ImGui::BeginDisabled(!ready || task_.running());
    ui::label("Door");
    if (request_.door.empty()) ui::muted(ready ? "Drag a box around the door on the image." : "Add an image first.");
    static constexpr float kSizes[] = {1.3f, 1.8f, 2.5f, 3.5f};
    int preset = -1;
    for (int i = 0; i < 4; ++i)
        if (std::abs(doorSize_ - kSizes[i]) < 0.01f) preset = i;
    if (ui::choice("preset", preset, {"Door", "Large", "Gate", "Portal"})) doorSize_ = kSizes[preset];
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##doorsize", &doorSize_, 1.0f, 5.0f, "%.1f x character", ImGuiSliderFlags_AlwaysClamp);
    ui::label("Depth");
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##depth", &depth_, 0.4f, 1.3f, "%.2f x front", ImGuiSliderFlags_AlwaysClamp);
    ui::label("Front faces");
    ui::choice("facing", facing_, {"Left", "Right"});
    ImGui::EndDisabled();

    request_.doorSize = doorSize_;
    request_.depth = depth_;
    request_.facing = facing_ ? Facing::Right : Facing::Left;
    request_.referenceSize = project_->referenceSize();
    request_.tileWidth = project_->tileWidth();

    if (ready && request_.door.height >= 4) {
        const BuildingPlan plan = planFor(request_, content_);
        sizePreview(plan);
        std::string text = "Up to " + std::to_string(plan.canvas.width) + " x " + std::to_string(plan.canvas.height) + " px";
        if (plan.frontTiles) {
            char adjusted[64];
            std::snprintf(adjusted, sizeof(adjusted), ". Door %.2f x to fit the grid", plan.doorSize);
            text += ", " + std::to_string(plan.frontTiles) + " x " + std::to_string(plan.sideTiles) + " tiles" + adjusted;
        }
        ui::muted(text);
        if (std::max(plan.canvas.width, plan.canvas.height) > kLargeSprite)
            ui::warning("This is a very large sprite. Check the door size, or use a smaller one.");
    }
    generateControls(ready && request_.door.height >= 4);
}

void App::heightPreview(Size size) {
    const ImVec2 from = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = 150;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(from, {from.x + width, from.y + height}, color(95), 4);
    ImGui::Dummy({width, height});
    // The reference itself next to a character, both at their size in the game.
    const float person = static_cast<float>(project_->referenceSize());
    const float tall = height_ * person, wide = tall * static_cast<float>(content_.width) / static_cast<float>(content_.height);
    const float gap = person * 0.35f, total = wide + gap + person * 0.3f;
    const float s = std::min((width - 24) / total, (height - 24) / std::max(tall, person));
    const float left = from.x + (width - total * s) / 2, floor = from.y + height - 12;
    const float tw = static_cast<float>(referenceTexture_.width()), th = static_cast<float>(referenceTexture_.height());
    const ImVec2 uv0{static_cast<float>(content_.x) / tw, static_cast<float>(content_.y) / th};
    const ImVec2 uv1{static_cast<float>(content_.x + content_.width) / tw, static_cast<float>(content_.y + content_.height) / th};
    draw->AddImage(referenceTexture_.id(), {left, floor - tall * s}, {left + wide * s, floor}, uv0, uv1);
    ui::person(draw, {left + (wide + gap + person * 0.15f) * s, floor}, person * s);
    ui::muted("About " + std::to_string(size.width) + " x " + std::to_string(size.height) + " px");
    if (std::max(size.width, size.height) > kLargeSprite) ui::warning("This is a very large sprite. Check the height.");
}

void App::objectControls() {
    ui::label("Name");
    ui::input("##sprite", spriteName_, -1);
    const bool ready = !content_.empty();
    ImGui::BeginDisabled(!ready || task_.running());
    ui::label("Height");
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##height", &height_, 0.2f, 8.0f, "%.1f x character",
                       ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
    ui::label("Shape");
    ui::choice("shape", shape_, {"Round", "Square"});
    if (shape_ == 1) {
        ui::label("Front faces");
        ui::choice("facing", facing_, {"Left", "Right"});
    }
    ImGui::EndDisabled();
    object_.height = height_;
    object_.shape = shape_ ? ObjectShape::Edged : ObjectShape::Round;
    object_.facing = facing_ ? Facing::Right : Facing::Left;
    object_.referenceSize = project_->referenceSize();
    if (ready) heightPreview(objectSize(object_, content_));
    generateControls(ready);
}

void App::progress() {
    ImGui::ProgressBar(static_cast<float>(task_.fraction()), {-1, 8}, "");
    ui::muted(task_.cancelling() ? "Stopping..." : task_.step() + ". This takes 2 to 3 minutes.");
    if (ui::button("Cancel", {-1, 0}, !task_.cancelling())) task_.requestCancel();
}

void App::generateControls(bool ready) {
    if (task_.running() && !content_.empty()) {
        progress();
        return;
    }
    if (ui::primaryButton("Generate", {-1, 44}, ready && !task_.running() && !spriteName_.empty())) generate();
    if (!content_.empty() && ui::button("Change image", {-1, 0})) pick(Pick::Reference);
}

void App::generate() {
    const auto made = std::make_shared<Made>();
    const auto finish = [this, made](const std::string& error) {
        if (!error.empty()) {
            if (error != Task::kCancelled) show(error);
            return;
        }
        result_ = std::move(*made);
        resultTexture_ = ui::Texture(renderer_, result_->sprite);
    };
    if (screen_ == Screen::Object) {
        ObjectRequest request = object_;
        request.front = reference_;
        task_.start(
            [made, request = std::move(request)](const Job& job) {
                ObjectResult r = generateObject(loadSettings(), request, job);
                *made = {std::move(r.sprite), r.anchorX, r.anchorY, r.warning};
            },
            finish);
        return;
    }
    BuildingRequest request = request_;
    request.front = cut_;
    task_.start(
        [made, request = std::move(request)](const Job& job) {
            BuildingResult r = generateBuilding(loadSettings(), request, job);
            *made = {std::move(r.sprite), r.anchorX, r.anchorY, r.warning};
        },
        finish);
}

void App::saveResult() {
    guarded([&] {
        Sprite sprite;
        sprite.name = spriteName_;
        sprite.anchorX = result_->anchorX;
        sprite.anchorY = result_->anchorY;
        const char* facing = facing_ ? "right" : "left";
        if (screen_ == Screen::Object) {
            sprite.type = SpriteType::Object;
            sprite.settings = nlohmann::json{{"height", object_.height},
                                             {"shape", shape_ ? "square" : "round"},
                                             {"facing", facing},
                                             {"seed", object_.seed}}
                                  .dump();
        } else {
            sprite.type = SpriteType::Building;
            const Box& d = request_.door;
            sprite.settings = nlohmann::json{{"door", {d.x, d.y, d.width, d.height}},
                                             {"doorSize", request_.doorSize},
                                             {"depth", request_.depth},
                                             {"facing", facing},
                                             {"seed", request_.seed}}
                                  .dump();
        }
        project_->add(sprite, result_->sprite, reference_);
        screen_ = Screen::Library;
        filter_ = 0;
    });
}

void App::resultControls() {
    ui::label("Name");
    ui::input("##sprite", spriteName_, -1);
    ImGui::BeginDisabled(task_.running());
    ui::muted(std::to_string(result_->sprite.width()) + " x " + std::to_string(result_->sprite.height()) + " px");
    if (!result_->warning.empty()) ui::warning(result_->warning);
    const bool save = ui::primaryButton("Save to project", {-1, 44}, !spriteName_.empty());
    const bool again = ui::button("Try again", {-1, 0});
    ImGui::EndDisabled();
    if (task_.running()) {
        progress();
    } else if (save) {
        saveResult();
    } else if (again) {
        ++request_.seed;
        ++object_.seed;
        generate();
    } else if (ui::button("Change settings", {-1, 0})) {
        result_.reset();
    }
}

void App::generatedScreen() {
    const bool object = screen_ == Screen::Object;
    const bool back = header(object ? "New world object" : "New building");
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const ImVec2 view{room.x - kPanel - 24, room.y};
    if (result_) {
        const ImVec2 from = ImGui::GetCursorScreenPos(), to{from.x + view.x, from.y + view.y};
        ImGui::GetWindowDrawList()->AddRectFilled(from, to, color(45), 4);
        ui::drawFitted(ImGui::GetWindowDrawList(), resultTexture_, {from.x + 16, from.y + 16}, {to.x - 16, to.y - 16}, true);
        ImGui::Dummy(view);
    } else {
        referenceView(view);
    }
    ImGui::SameLine(0, 24);
    ImGui::BeginChild("controls", {0, 0});
    if (result_)
        resultControls();
    else if (object)
        objectControls();
    else
        buildingControls();
    ImGui::EndChild();
    if (back) leaveCreate();
}

void App::tileScreen() {
    const bool back = header("New ground tile");
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const ImVec2 view{room.x - kPanel - 24, room.y};
    if (tile_.empty()) {
        referenceView(view);
    } else {
        // The tile repeated, so seams would be visible.
        const ImVec2 from = ImGui::GetCursorScreenPos(), to{from.x + view.x, from.y + view.y};
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(from, to, color(18), 4);
        constexpr int kCount = 6;
        const float w = static_cast<float>(tile_.width());
        const float s = std::max(1.0f, std::floor(std::min((view.x - 32) / (w * kCount), (view.y - 32) / (w / 2 * kCount))));
        const ImVec2 top{std::floor((from.x + to.x) / 2), std::floor((from.y + to.y - w / 2 * kCount * s) / 2)};
        for (int row = 0; row < kCount; ++row)
            for (int col = 0; col < kCount; ++col) {
                const ImVec2 at{top.x + static_cast<float>(col - row) * w / 2 * s - w / 2 * s,
                                top.y + static_cast<float>(col + row) * w / 4 * s};
                ui::drawImage(draw, tileTexture_, at, {at.x + w * s, at.y + w / 2 * s}, true);
            }
        ImGui::Dummy(view);
    }
    ImGui::SameLine(0, 24);
    ImGui::BeginChild("controls", {0, 0});
    ui::label("Name");
    ui::input("##sprite", spriteName_, -1);
    ui::label("Tile size");
    if (project_->tileWidth()) {
        ui::muted(std::to_string(project_->tileWidth()) + " x " + std::to_string(project_->tileWidth() / 2) +
                  " px, set by the project grid");
    } else if (ui::choice("size", tileChoice_, {"32 x 16", "64 x 32"}) && !reference_.empty()) {
        guarded([&] {
            tile_ = makeGroundTile(reference_, tileChoice_ ? 64 : 32);
            tileTexture_ = ui::Texture(renderer_, tile_);
        });
    }
    ImGui::Dummy({0, 8});
    if (ui::primaryButton("Save to project", {-1, 44}, !tile_.empty() && !spriteName_.empty()))
        guarded([&] {
            Sprite sprite;
            sprite.name = spriteName_;
            sprite.type = SpriteType::Tile;
            sprite.anchorX = tile_.width() / 2;
            sprite.anchorY = tile_.height() - 1;
            project_->add(sprite, tile_, reference_);
            screen_ = Screen::Library;
            filter_ = 0;
        });
    if (!tile_.empty() && ui::button("Change image", {-1, 0})) pick(Pick::Reference);
    ImGui::EndChild();
    if (back) leaveCreate();
}

}  // namespace iso

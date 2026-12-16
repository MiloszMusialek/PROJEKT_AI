#include "app/app.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace iso {
namespace fs = std::filesystem;
namespace {

constexpr std::array kTypes = {SpriteType::Character, SpriteType::Building, SpriteType::Object, SpriteType::Tile};
constexpr std::array kTypeLabels = {"Characters", "Buildings", "World objects", "Ground tiles"};

fs::path memoryFile() {
    char* folder = SDL_GetPrefPath("PROJEKT_AI", "PROJEKT_AI");
    const fs::path path = folder ? fs::path(folder) / "app.json" : fs::path("app.json");
    SDL_free(folder);
    return path;
}

}  // namespace

App::App(SDL_Window* window, SDL_Renderer* renderer, ui::Fonts fonts)
    : window_(window), renderer_(renderer), fonts_(fonts) {
    if (const char* documents = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS))
        location_ = (fs::path(documents) / "Pixel art projects").make_preferred().string();
    loadMemory();
}

void App::loadMemory() {
    try {
        std::ifstream in(memoryFile());
        if (!in) return;
        const auto data = nlohmann::json::parse(in);
        recent_ = data.value("recent", recent_);
        tipsSeen_ = data.value("tipsSeen", tipsSeen_);
    } catch (const std::exception&) {
        // Only conveniences are stored here, so a damaged file is simply replaced.
    }
}

void App::saveMemory() const {
    std::ofstream(memoryFile()) << nlohmann::json{{"recent", recent_}, {"tipsSeen", tipsSeen_}}.dump(2);
}

void App::openProject(const std::string& folder) {
    guarded([&] {
        project_ = Project::open(fs::path(folder));
        thumbnails_.clear();
        selected_.clear();
        filter_ = 0;
        screen_ = Screen::Library;
        const std::string path = project_->folder().string();
        std::erase(recent_, path);
        recent_.insert(recent_.begin(), path);
        if (recent_.size() > 8) recent_.resize(8);
        saveMemory();
    });
}

void App::frame() {
    task_.poll();
    std::vector<std::pair<Pick, std::string>> picks;
    {
        const std::lock_guard lock(pickMutex_);
        picks.swap(picks_);
    }
    for (const auto& [what, path] : picks) picked(what, path);

    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->WorkPos);
    ImGui::SetNextWindowSize(view->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("##main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
    switch (screen_) {
        case Screen::Start: startScreen(); break;
        case Screen::Library: libraryScreen(); break;
        case Screen::Character:
        case Screen::Building:
        case Screen::Object: generatedScreen(); break;
        case Screen::Tile: tileScreen(); break;
    }
    popups();
    ImGui::End();
}

void App::popups() {
    const ImVec2 middle = ImGui::GetMainViewport()->GetCenter();
    const auto modal = [&](const char* id, std::string& text) {
        if (text.empty()) return;
        if (!ImGui::IsPopupOpen(id)) ImGui::OpenPopup(id);
        ImGui::SetNextWindowPos(middle, ImGuiCond_Always, {0.5f, 0.5f});
        ImGui::SetNextWindowSize({480, 0});
        if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::PushTextWrapPos(0);
            ImGui::TextUnformatted(text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Dummy({0, 6});
            if (ui::primaryButton("OK", {120, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                text.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    };
    if (message_.empty()) modal("##tip", tip_);
    modal("##message", message_);
}

void App::startScreen() {
    ImGui::PushFont(fonts_.title);
    ImGui::TextUnformatted("PROJEKT AI");
    ImGui::PopFont();
    ImGui::Dummy({0, 12});

    ImGui::BeginChild("new", {440, 0});
    ImGui::PushFont(fonts_.title);
    ImGui::TextUnformatted("New project");
    ImGui::PopFont();
    ui::label("Name");
    ui::input("##name", newName_, -1);
    ui::label("Reference sprite size");
    ui::choice("reference", newReference_, {"32 x 32", "64 x 64"});
    ui::muted("The canvas your characters fit in. Buildings are scaled to match it.");
    ui::label("Grid snapping");
    ui::choice("grid", newGrid_, {"Off", "On"});
    if (newGrid_) {
        ui::label("Ground tile size");
        ui::choice("tile", newTile_, {"32 x 16", "64 x 32"});
    }
    ui::label("Location");
    ui::muted(location_);
    if (ui::button("Change")) pick(Pick::NewLocation);
    ImGui::Dummy({0, 10});
    if (ui::primaryButton("Create project", {-1, 44}, !newName_.empty() && !location_.empty())) {
        guarded([&] {
            const fs::path folder = fs::path(location_) / fileNameFor(newName_);
            Project::create(folder, newName_, newReference_ ? 64 : 32, newGrid_ ? (newTile_ ? 64 : 32) : 0);
            openProject(folder.string());
        });
    }
    ImGui::EndChild();

    ImGui::SameLine(0, 70);
    ImGui::BeginChild("recent", {0, 0});
    ImGui::PushFont(fonts_.title);
    ImGui::TextUnformatted("Open project");
    ImGui::PopFont();
    ImGui::Dummy({0, 4});
    if (ui::button("Choose folder")) pick(Pick::ProjectFolder);
    ImGui::Dummy({0, 8});
    std::string chosen;
    for (const std::string& path : recent_) {
        ImGui::PushID(path.c_str());
        const ImVec2 at = ImGui::GetCursorPos();
        if (ImGui::Selectable("##open", false, 0, {0, 50})) chosen = path;
        ImGui::SetCursorPos({at.x + 10, at.y + 3});
        ImGui::TextUnformatted(fs::path(path).filename().string().c_str());
        ImGui::SetCursorPos({at.x + 10, at.y + 25});
        ImGui::TextDisabled("%s", path.c_str());
        ImGui::SetCursorPos({at.x, at.y + 56});
        ImGui::Dummy({0, 0});
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (!chosen.empty()) openProject(chosen);
}

ui::Texture& App::thumbnail(const Sprite& sprite) {
    const auto it = thumbnails_.find(sprite.id);
    if (it != thumbnails_.end()) return it->second;
    ui::Texture texture;
    try {
        texture = ui::Texture(renderer_, loadImage(project_->spritePath(sprite).string()));
    } catch (const std::exception&) {
        // Drawn as "missing" in the library.
    }
    return thumbnails_.emplace(sprite.id, std::move(texture)).first->second;
}

void App::libraryScreen() {
    ImGui::BeginChild("sidebar", {220, 0});
    ImGui::PushFont(fonts_.title);
    ImGui::TextWrapped("%s", project_->name().c_str());
    ImGui::PopFont();
    const std::string info = "Reference " + std::to_string(project_->referenceSize()) + " px, " +
                             (project_->tileWidth() ? "grid " + std::to_string(project_->tileWidth()) + " x " +
                                                          std::to_string(project_->tileWidth() / 2)
                                                    : std::string("no grid"));
    ui::muted(info);
    ImGui::Dummy({0, 10});
    const auto& sprites = project_->sprites();
    for (int i = 0; i <= 4; ++i) {
        const auto count = i == 0 ? static_cast<std::ptrdiff_t>(sprites.size())
                                  : std::count_if(sprites.begin(), sprites.end(), [&](const Sprite& s) {
                                        return s.type == kTypes[static_cast<std::size_t>(i - 1)];
                                    });
        const std::string text = std::string(i ? kTypeLabels[static_cast<std::size_t>(i - 1)] : "All sprites") +
                                 "   " + std::to_string(count);
        if (ImGui::Selectable((text + "##" + std::to_string(i)).c_str(), filter_ == i, 0, {0, 28})) filter_ = i;
    }
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 92);
    if (ui::button("Export project", {-1, 0}, !sprites.empty())) pick(Pick::ExportFolder);
    const bool close = ui::button("Close project", {-1, 0});
    ImGui::EndChild();

    ImGui::SameLine(0, 24);
    const bool detail = !selected_.empty();
    ImGui::BeginChild("content", {detail ? -340.0f : 0.0f, 0});
    if (ui::primaryButton("Create character")) beginCreate(Screen::Character);
    ImGui::SameLine();
    if (ui::primaryButton("Create building")) beginCreate(Screen::Building);
    ImGui::SameLine();
    if (ui::primaryButton("Create ground tile")) beginCreate(Screen::Tile);
    ImGui::SameLine();
    if (ui::primaryButton("Create world object")) beginCreate(Screen::Object);
    ImGui::Dummy({0, 6});

    constexpr float kCard = 190;
    const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + 10) / (kCard + 10)));
    int shown = 0;
    for (const Sprite& sprite : sprites) {
        if (filter_ && sprite.type != kTypes[static_cast<std::size_t>(filter_ - 1)]) continue;
        if (shown++ % columns) ImGui::SameLine();
        ImGui::PushID(sprite.id.c_str());
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("card", {kCard, kCard + 34})) {
            selected_ = sprite.id;
            editedName_ = sprite.name;
            confirmDelete_ = false;
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const bool active = selected_ == sprite.id;
        draw->AddRectFilled(at, {at.x + kCard, at.y + kCard}, ImGui::IsItemHovered() ? IM_COL32(26, 26, 27, 255) : IM_COL32(18, 18, 18, 255), 4);
        if (active) draw->AddRect(at, {at.x + kCard, at.y + kCard}, IM_COL32(225, 225, 225, 255), 4.0f, 2.0f);
        const ui::Texture& texture = thumbnail(sprite);
        if (texture)
            ui::drawFitted(draw, texture, {at.x + 12, at.y + 12}, {at.x + kCard - 12, at.y + kCard - 12}, true,
                           0, sprite.frames);
        else
            draw->AddText({at.x + 12, at.y + 12}, IM_COL32(242, 194, 115, 255), "File missing");
        draw->PushClipRect(at, {at.x + kCard, at.y + kCard + 34}, true);
        draw->AddText({at.x + 2, at.y + kCard + 6}, IM_COL32(237, 237, 237, 255), sprite.name.c_str());
        draw->PopClipRect();
        ImGui::PopID();
    }
    if (shown == 0) ui::muted(filter_ ? "Nothing here yet." : "No sprites yet. Choose what to create above.");
    ImGui::EndChild();
    if (detail) {
        ImGui::SameLine(0, 20);
        detailPanel();
    }
    if (close) {
        project_.reset();
        thumbnails_.clear();
        selected_.clear();
        screen_ = Screen::Start;
    }
}

void App::detailPanel() {
    const auto& sprites = project_->sprites();
    const auto it = std::find_if(sprites.begin(), sprites.end(), [&](const Sprite& s) { return s.id == selected_; });
    if (it == sprites.end()) {
        selected_.clear();
        return;
    }
    const Sprite sprite = *it;
    ImGui::BeginChild("detail", {0, 0});
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float side = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + side, at.y + side}, IM_COL32(18, 18, 18, 255), 4);
    ui::drawFitted(ImGui::GetWindowDrawList(), thumbnail(sprite), {at.x + 10, at.y + 10},
                   {at.x + side - 10, at.y + side - 10}, true, ui::turning(sprite.frames), sprite.frames);
    ImGui::Dummy({side, side});
    ui::input("##rename", editedName_, -1);
    if (ImGui::IsItemDeactivatedAfterEdit() && !editedName_.empty())
        guarded([&] { project_->rename(sprite.id, editedName_); });
    ui::muted(std::to_string(sprite.width) + " x " + std::to_string(sprite.height) + " px" +
              (sprite.frames > 1 ? ", " + std::to_string(sprite.frames) + " directions" : ""));
    if (ui::primaryButton("Export PNG", {-1, 0})) pick(Pick::ExportSprite);
    if (!confirmDelete_) {
        if (ui::button("Delete", {-1, 0})) confirmDelete_ = true;
    } else {
        ui::warning("Delete this sprite for good?");
        const float half = (side - 10) / 2;
        if (ui::button("Delete", {half, 0})) {
            guarded([&] { project_->remove(sprite.id); });
            thumbnails_.erase(sprite.id);
            selected_.clear();
            confirmDelete_ = false;
        }
        ImGui::SameLine();
        if (ui::button("Keep", {half, 0})) confirmDelete_ = false;
    }
    if (ui::button("Close", {-1, 0})) selected_.clear();
    ImGui::EndChild();
}

void App::pick(Pick what) {
    struct Request {
        App* app;
        Pick what;
    };
    const auto answer = [](void* data, const char* const* files, int) {
        const std::unique_ptr<Request> request(static_cast<Request*>(data));
        if (!files || !*files) return;
        const std::lock_guard lock(request->app->pickMutex_);
        request->app->picks_.emplace_back(request->what, *files);
    };
    auto* request = new Request{this, what};
    static const SDL_DialogFileFilter images[] = {{"Images", "png;jpg;jpeg;bmp"}};
    static const SDL_DialogFileFilter png[] = {{"PNG image", "png"}};
    static std::string suggested;
    if (what == Pick::Reference) {
        SDL_ShowOpenFileDialog(answer, request, window_, images, 1, nullptr, false);
    } else if (what == Pick::ExportSprite) {
        suggested = selected_ + ".png";
        SDL_ShowSaveFileDialog(answer, request, window_, png, 1, suggested.c_str());
    } else {
        SDL_ShowOpenFolderDialog(answer, request, window_, nullptr, false);
    }
}

void App::picked(Pick what, const std::string& path) {
    switch (what) {
        case Pick::Reference: loadReference(path); break;
        case Pick::ProjectFolder: openProject(path); break;
        case Pick::NewLocation: location_ = path; break;
        case Pick::ExportFolder:
            if (!project_) break;
            guarded([&] {
                const fs::path target = fs::path(path) / (fileNameFor(project_->name()) + "_export");
                project_->exportAll(target);
                show("Exported " + std::to_string(project_->sprites().size()) + " sprites to\n" + target.string());
            });
            break;
        case Pick::ExportSprite:
            if (!project_) break;
            for (const Sprite& s : project_->sprites())
                if (s.id == selected_) guarded([&] {
                    fs::path target(path);
                    if (target.extension() != ".png") target += ".png";
                    fs::copy_file(project_->spritePath(s), target, fs::copy_options::overwrite_existing);
                });
            break;
    }
}

void App::dropFile(const std::string& path) {
    if (screen_ != Screen::Start && screen_ != Screen::Library) loadReference(path);
}

}  // namespace iso

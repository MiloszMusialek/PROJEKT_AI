#pragma once
#include <array>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "app/task.hpp"
#include "app/ui.hpp"
#include "pipeline/building.hpp"
#include "pipeline/character.hpp"
#include "pipeline/object.hpp"
#include "project/project.hpp"

namespace iso {

class App {
public:
    App(SDL_Window* window, SDL_Renderer* renderer, ui::Fonts fonts);
    void frame();
    void dropFile(const std::string& path);
    void openProject(const std::string& folder);

private:
    enum class Screen { Start, Library, Character, Building, Object, Tile };
    enum class Pick { Reference, ProjectFolder, NewLocation, ExportFolder, ExportSprite };

    void startScreen();
    void libraryScreen();
    void detailPanel();
    void generatedScreen();  // everything except ground tiles
    void characterControls();
    void directionsView(ImVec2 size);
    void buildingControls();
    void objectControls();
    void generateControls(bool ready);
    void resultControls();
    void progress();
    void referenceView(ImVec2 size);
    void sizePreview(const BuildingPlan& plan);
    void heightPreview(Size size);
    void tileScreen();
    void popups();

    void pick(Pick what);
    void picked(Pick what, const std::string& path);
    void loadReference(const std::string& path);
    void generate();
    void redoDirection();
    void saveResult();
    void beginCreate(Screen screen);
    void leaveCreate();
    void show(const std::string& message) { message_ = message; }
    // Runs something that may fail and shows the reason when it does.
    template <class F>
    void guarded(F&& action) {
        try {
            action();
        } catch (const std::exception& error) {
            show(error.what());
        }
    }
    ui::Texture& thumbnail(const Sprite& sprite);
    bool header(const char* title);

    void loadMemory();
    void saveMemory() const;

    SDL_Window* window_;
    SDL_Renderer* renderer_;
    ui::Fonts fonts_;
    // A finished sprite that is not saved yet.
    struct Made {
        Image sprite;
        int anchorX = 0, anchorY = 0;
        std::string warning;
        DirectionViews views;  // only for characters
    };

    Screen screen_ = Screen::Start;
    std::optional<Project> project_;
    std::string message_;

    // Start screen
    std::string newName_ = "My project", location_;
    int newReference_ = 1, newGrid_ = 0, newTile_ = 0;

    // Library
    int filter_ = 0;
    std::string selected_, editedName_;
    bool confirmDelete_ = false;
    std::map<std::string, ui::Texture> thumbnails_;

    // Create screens
    std::string spriteName_;
    std::string tip_;
    Image reference_, cut_;
    ui::Texture referenceTexture_, resultTexture_, tileTexture_;
    Box content_;
    BuildingRequest request_;
    float doorSize_ = 1.3f, depth_ = 0.7f;
    int facing_ = 0, tileChoice_ = 0;
    bool dragging_ = false;
    ImVec2 dragStart_{};
    ObjectRequest object_;
    float height_ = 1;
    CharacterRequest character_;
    int direction_ = 0;     // selected in the result
    std::string duration_;  // how long the running work takes
    int shape_ = 0;
    std::optional<Made> result_;
    Image tile_;
    Task task_;

    // Remembered between runs
    std::vector<std::string> recent_;
    std::set<std::string> tipsSeen_;

    // File dialogs answer from another thread.
    std::mutex pickMutex_;
    std::vector<std::pair<Pick, std::string>> picks_;
};

}  // namespace iso

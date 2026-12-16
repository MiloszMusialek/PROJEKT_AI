#pragma once
#include <filesystem>
#include <string>
#include <vector>

#include "core/image.hpp"

namespace iso {

enum class SpriteType { Character, Building, Object, Tile };
const char* typeName(SpriteType type);  // "character", "building", "object", "tile"

struct Sprite {
    std::string id;         // also the file name, unique in the project
    std::string name;
    SpriteType type = SpriteType::Building;
    int width = 0, height = 0;     // of one frame
    int frames = 1;                // 8 for characters: one per direction, side by side
    int anchorX = 0, anchorY = 0;  // point that stands on the ground
    std::string settings;   // JSON text with the options it was made with
};

// A project is a plain folder: project.json, sprites/ and references/.
class Project {
public:
    static Project create(const std::filesystem::path& folder, const std::string& name, int referenceSize,
                          int tileWidth);
    static Project open(const std::filesystem::path& folder);

    const std::string& name() const { return name_; }
    const std::filesystem::path& folder() const { return folder_; }
    int referenceSize() const { return referenceSize_; }
    int tileWidth() const { return tileWidth_; }  // 0 when grid snapping is off
    const std::vector<Sprite>& sprites() const { return sprites_; }

    // Saves the image and its reference, then the project file.
    void add(Sprite sprite, const Image& image, const Image& reference);
    void rename(const std::string& id, const std::string& name);
    void remove(const std::string& id);
    std::filesystem::path spritePath(const Sprite& sprite) const;

    // Writes every sprite as PNG into a folder per type, with sprites.json beside them.
    void exportAll(const std::filesystem::path& target) const;

private:
    void save() const;
    std::filesystem::path folder_;
    std::string name_;
    int referenceSize_ = 64;
    int tileWidth_ = 0;
    std::vector<Sprite> sprites_;
};

// Turns a name into something safe to use as a file name.
std::string fileNameFor(const std::string& name);

}  // namespace iso

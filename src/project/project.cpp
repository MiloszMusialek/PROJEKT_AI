#include "project/project.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "core/character_sheet.hpp"

namespace iso {
namespace fs = std::filesystem;
using nlohmann::json;
namespace {

constexpr int kVersion = 1;

void writeText(const fs::path& path, const std::string& text) {
    // Write beside the file and swap, so a crash never leaves half a project file.
    fs::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary);
        out << text;
        out.flush();
        if (!out) throw std::runtime_error("Could not write " + path.string());
    }
    fs::rename(temporary, path);
}

json describe(const Sprite& s) {
    return {{"id", s.id},         {"name", s.name},       {"type", typeName(s.type)}, {"width", s.width},
            {"height", s.height}, {"anchorX", s.anchorX}, {"anchorY", s.anchorY},
            {"frames", s.frames}};
}

SpriteType typeFrom(const std::string& name) {
    for (SpriteType type : {SpriteType::Character, SpriteType::Building, SpriteType::Object, SpriteType::Tile})
        if (name == typeName(type)) return type;
    throw std::runtime_error("Unknown sprite type: " + name);
}

}  // namespace

const char* typeName(SpriteType type) {
    switch (type) {
        case SpriteType::Character: return "character";
        case SpriteType::Building: return "building";
        case SpriteType::Object: return "object";
        case SpriteType::Tile: return "tile";
    }
    return "";
}

std::string fileNameFor(const std::string& name) {
    std::string out;
    for (char c : name) {
        const auto u = static_cast<unsigned char>(c);
        const bool bad = u < 32 || std::string("<>:\"/\\|?*").find(c) != std::string::npos;
        out += bad ? '_' : c == ' ' ? '_' : c;
    }
    while (!out.empty() && (out.back() == '.' || out.back() == '_')) out.pop_back();
    std::string upper = out.substr(0, out.find('.'));
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; });
    const bool device = upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL" ||
                        (upper.size() == 4 && (upper.starts_with("COM") || upper.starts_with("LPT")));
    if (out.empty()) return "sprite";
    return device ? "_" + out : out;
}

Project Project::create(const fs::path& folder, const std::string& name, int referenceSize, int tileWidth) {
    if (referenceSize != 32 && referenceSize != 64) throw std::runtime_error("The reference size must be 32 or 64.");
    if (fs::exists(folder / "project.json")) throw std::runtime_error("This folder already contains a project.");
    Project project;
    project.folder_ = folder;
    project.name_ = name;
    project.referenceSize_ = referenceSize;
    project.tileWidth_ = tileWidth;
    fs::create_directories(folder / "sprites");
    fs::create_directories(folder / "references");
    project.save();
    return project;
}

Project Project::open(const fs::path& folder) {
    std::ifstream in(folder / "project.json", std::ios::binary);
    if (!in) throw std::runtime_error("No project was found in " + folder.string());
    try {
        const json data = json::parse(in);
        if (data.at("version").get<int>() > kVersion)
            throw std::runtime_error("This project was made with a newer version of the app.");
        Project project;
        project.folder_ = folder;
        project.name_ = data.at("name").get<std::string>();
        project.referenceSize_ = data.at("referenceSize").get<int>();
        project.tileWidth_ = data.at("tileWidth").get<int>();
        for (const json& item : data.at("sprites")) {
            Sprite s;
            s.id = item.at("id").get<std::string>();
            s.name = item.at("name").get<std::string>();
            s.type = typeFrom(item.at("type").get<std::string>());
            s.width = item.at("width").get<int>();
            s.height = item.at("height").get<int>();
            s.anchorX = item.at("anchorX").get<int>();
            s.anchorY = item.at("anchorY").get<int>();
            s.frames = item.value("frames", 1);
            if (s.frames < 1) throw std::runtime_error("The project file contains an invalid frame count.");
            s.settings = item.value("settings", json::object()).dump();
            if (fileNameFor(s.id) != s.id) throw std::runtime_error("The project file contains an invalid id.");
            project.sprites_.push_back(std::move(s));
        }
        return project;
    } catch (const json::exception&) {
        throw std::runtime_error("The project file is damaged: " + (folder / "project.json").string());
    }
}

void Project::save() const {
    json data{{"version", kVersion},
              {"name", name_},
              {"referenceSize", referenceSize_},
              {"tileWidth", tileWidth_},
              {"sprites", json::array()}};
    for (const Sprite& s : sprites_) {
        json item = describe(s);
        item["settings"] = s.settings.empty() ? json::object() : json::parse(s.settings);
        data["sprites"].push_back(std::move(item));
    }
    writeText(folder_ / "project.json", data.dump(2));
}

fs::path Project::spritePath(const Sprite& sprite) const { return folder_ / "sprites" / (sprite.id + ".png"); }

void Project::add(Sprite sprite, const Image& image, const Image& reference) {
    const std::string base = fileNameFor(sprite.name);
    sprite.id = base;
    const auto taken = [&] {
        return fs::exists(spritePath(sprite)) ||
               std::any_of(sprites_.begin(), sprites_.end(), [&](const Sprite& s) { return s.id == sprite.id; });
    };
    for (int i = 2; taken(); ++i) sprite.id = base + "_" + std::to_string(i);
    if (sprite.frames < 1 || image.width() % sprite.frames) throw std::runtime_error("The frames do not fit this image.");
    sprite.width = image.width() / sprite.frames;
    sprite.height = image.height();
    savePng(image, spritePath(sprite).string());
    savePng(reference, (folder_ / "references" / (sprite.id + ".png")).string());
    sprites_.push_back(std::move(sprite));
    save();
}

void Project::rename(const std::string& id, const std::string& name) {
    for (Sprite& s : sprites_)
        if (s.id == id) s.name = name;
    save();
}

void Project::remove(const std::string& id) {
    const auto it = std::find_if(sprites_.begin(), sprites_.end(), [&](const Sprite& s) { return s.id == id; });
    if (it == sprites_.end()) return;
    const Sprite gone = *it;
    sprites_.erase(it);
    save();
    std::error_code ignored;
    fs::remove(spritePath(gone), ignored);
    fs::remove(folder_ / "references" / (gone.id + ".png"), ignored);
}

void Project::exportAll(const fs::path& target) const {
    json list = json::array();
    for (const Sprite& s : sprites_) {
        const std::string folder = std::string(typeName(s.type)) + "s";
        fs::create_directories(target / folder);
        fs::copy_file(spritePath(s), target / folder / (s.id + ".png"), fs::copy_options::overwrite_existing);
        json item = describe(s);
        if (s.type == SpriteType::Character && s.frames == kDirections) item["directions"] = kDirectionNames;
        item["file"] = folder + "/" + s.id + ".png";
        list.push_back(std::move(item));
    }
    writeText(target / "sprites.json", json{{"project", name_},
                                            {"referenceSize", referenceSize_},
                                            {"tileWidth", tileWidth_},
                                            {"tileHeight", tileWidth_ / 2},
                                            {"sprites", list}}
                                           .dump(2));
}

}  // namespace iso

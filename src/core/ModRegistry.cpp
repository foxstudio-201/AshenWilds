#include "core/ModRegistry.h"

#include <fstream>
#include <regex>
#include <sstream>
#include <algorithm>
#include <utility>

namespace {
std::string ReadString(const std::string& json, const std::string& key, const std::string& fallback) {
    const std::regex expression("\\\"" + key + "\\\"\\s*:\\s*\\\"([^\\\"]*)\\\"");
    std::smatch match;
    return std::regex_search(json, match, expression) ? match[1].str() : fallback;
}

bool ReadBool(const std::string& json, const std::string& key, bool fallback) {
    const std::regex expression("\\\"" + key + "\\\"\\s*:\\s*(true|false)", std::regex::icase);
    std::smatch match;
    if (!std::regex_search(json, match, expression)) return fallback;
    return match[1].str() == "true" || match[1].str() == "TRUE";
}

std::filesystem::path FindPlayerModel(const std::filesystem::path& root) {
    const auto modelDirectory = root / "models";
    for (const char* extension : {".glb", ".gltf", ".obj"}) {
        const auto candidate = modelDirectory / (std::string("player") + extension);
        if (std::filesystem::is_regular_file(candidate)) return candidate;
    }
    return {};
}
}

void ModRegistry::Scan(const std::filesystem::path& modsDirectory,const std::filesystem::path& profileDirectory) {
    root_ = std::filesystem::absolute(modsDirectory);
    library_=std::filesystem::absolute(profileDirectory/"player-skins");
    selectionFile_=library_/"active.txt";
    Refresh();
}

void ModRegistry::Refresh() {
    mods_.clear();
    selected_.clear();
    std::ifstream selection(selectionFile_);
    explicitSelection_=bool(std::getline(selection,selected_));
    std::error_code error;
    std::filesystem::create_directories(root_, error);
    error.clear();

    std::vector<std::filesystem::path> folders;
    for (const auto& entry : std::filesystem::directory_iterator(root_, error)) {
        if (error) break;
        if (entry.is_directory()) folders.push_back(entry.path());
    }
    std::sort(folders.begin(), folders.end());

    for (const auto& folder : folders) {
        const auto manifestPath = folder / "manifest.json";
        std::ifstream stream(manifestPath);
        if (!stream) continue;
        std::ostringstream buffer;
        buffer << stream.rdbuf();
        const std::string json = buffer.str();

        ModInfo mod;
        mod.root = folder;
        mod.id = ReadString(json, "id", folder.filename().string());
        mod.name = ReadString(json, "name", mod.id);
        mod.version = ReadString(json, "version", "0.0.0");
        mod.description = ReadString(json, "description", "No description provided.");
        mod.enabled = ReadBool(json, "enabled", true);
        mod.playerModel = FindPlayerModel(mod.root);
        mods_.push_back(std::move(mod));
    }
    error.clear();
    std::vector<std::filesystem::path> skins;
    for(const auto& entry:std::filesystem::directory_iterator(library_,error)) {
        if(entry.path().filename().string().starts_with("skin-") && entry.is_directory(error))skins.push_back(entry.path());
    }
    std::sort(skins.begin(),skins.end());
    for(const auto& skin:skins) {
        ModInfo mod;
        std::ifstream file(skin/"name.txt",std::ios::binary);
        if(!std::getline(file,mod.name) || mod.name.empty() || !std::filesystem::is_regular_file(skin/"player.glb",error))continue;
        mod.id="local/"+skin.filename().string();
        mod.root=skin;mod.playerModel=skin/"player.glb";
        mods_.push_back(std::move(mod));
    }
}

bool ModRegistry::SelectPlayer(const std::string& id) {
    if(!id.empty() && std::none_of(mods_.begin(),mods_.end(),[&](const ModInfo& m){return m.id==id && m.enabled && !m.playerModel.empty();}))return false;
    std::error_code ec;
    std::filesystem::create_directories(library_,ec);
    if(ec)return false;
    auto temp=selectionFile_;temp+=".tmp";
    std::ofstream out(temp,std::ios::trunc);out<<id<<'\n';out.close();
    if(!out)return false;
    std::filesystem::rename(temp,selectionFile_,ec);
    if(ec)return false;
    explicitSelection_=true;selected_=id;return true;
}

std::filesystem::path ModRegistry::GetPlayerModelOverride() const {
    for (const auto& mod : mods_) {
        if(mod.enabled && !mod.playerModel.empty() && (explicitSelection_ ? mod.id==selected_ : !mod.id.starts_with("local/")))return mod.playerModel;
    }
    return {};
}

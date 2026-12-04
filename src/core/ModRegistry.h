#pragma once
#include <filesystem>
#include <string>
#include <vector>

struct ModInfo {
    std::string id, name, version, description;
    std::filesystem::path root, playerModel;
    bool enabled=true;
};

class ModRegistry {
public:
    void Scan(const std::filesystem::path& modsDirectory,const std::filesystem::path& profileDirectory);
    void Refresh();
    bool SelectPlayer(const std::string& id);
    const std::vector<ModInfo>& GetMods() const {return mods_;}
    const std::filesystem::path& SkinLibrary() const {return library_;}
    std::filesystem::path GetPlayerModelOverride() const;
private:
    std::vector<ModInfo> mods_;
    std::filesystem::path root_,library_,selectionFile_;
    std::string selected_;
    bool explicitSelection_=false;
};

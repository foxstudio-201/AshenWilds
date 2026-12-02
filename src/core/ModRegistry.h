#pragma once

#include <filesystem>
#include <string>
#include <vector>

struct ModInfo {
    std::string id;
    std::string name;
    std::string version;
    std::string description;
    std::filesystem::path root;
    std::filesystem::path playerModel;
    bool enabled = true;
};

class ModRegistry {
public:
    void Scan(const std::filesystem::path& modsDirectory);
    const std::vector<ModInfo>& GetMods() const { return mods_; }
    std::filesystem::path GetPlayerModelOverride() const;

private:
    std::vector<ModInfo> mods_;
    std::filesystem::path root_;
};

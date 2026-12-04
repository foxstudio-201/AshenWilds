#pragma once
#include <filesystem>
#include <string>

struct SkinImportResult {
    std::string id, error;
};

std::filesystem::path ChoosePlayerSkin(void* owner);
SkinImportResult ImportPlayerSkin(std::filesystem::path source, const std::filesystem::path& library,
                                  const std::filesystem::path& gameDirectory);

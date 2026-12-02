#pragma once
#include "core/Appearance.h"
#include <string>

struct CharacterLibrary {
    std::string name,age,gender;
    std::vector<Appearance> skins;
    int active=0;
    int GenderOption() const;
    bool IsFemale() const {return GenderOption()==1;}
    bool Load(const std::filesystem::path& file);
    bool Save(const std::filesystem::path& file) const;
};

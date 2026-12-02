#pragma once
#include "raylib.h"
#include <array>
#include <iosfwd>
#include <filesystem>
#include <vector>

// Keep the original nine values stable: old appearance files serialize them in order.
enum class Part { Hair, Face, Eyes, Nose, Shirt, Trousers, Boots, Glasses, Cape, Ears, Mouth, Brows, Count };
constexpr int PartCount=static_cast<int>(Part::Count);
struct StyleChoice {
    int style=0, dye=0, rgb=-1;
    bool operator==(const StyleChoice&) const = default;
};
struct Dye { const char* name; Color color; };
struct PartMenu { const char* name; std::vector<const char*> styles; int defaultDye; };

const PartMenu& OptionsFor(Part part);
const std::vector<Dye>& PaletteFor(Part part);
struct CapeLayer {
    std::string asset, name;
    float x=.5f,y=.42f,width=.55f,angle=0,opacity=1;
    bool operator==(const CapeLayer&) const = default;
};
struct Appearance {
    unsigned wornMask=0;
    std::vector<CapeLayer> layers;
    bool female=false;
    std::array<float,2> chestSize{1.f,1.f};
    Appearance();
    std::array<StyleChoice,PartCount> parts;
    StyleChoice& operator[](Part p) {return parts[static_cast<int>(p)];}
    const StyleChoice& operator[](Part p) const {return parts[static_cast<int>(p)];}
    Color ColorFor(Part p) const;
    bool Read(std::istream& in);
    void Write(std::ostream& out) const;
    bool Load(const std::filesystem::path& file);
    bool Save(const std::filesystem::path& file) const;
    bool operator==(const Appearance&) const = default;
};

#pragma once
#include "core/Appearance.h"
#include <map>

// Images are stored once in the character's profile. The small composited map
// is shared by the UV editor and the deforming cloth.
class CapePrint {
public:
    void SetDirectory(const std::filesystem::path& path) {directory_=path;}
    const std::filesystem::path& Directory() const {return directory_;}
    bool Import(const std::filesystem::path& file,CapeLayer& result,std::string& error);
    void Compose(const Appearance& look);
    Texture2D Texture() const {return composite_;}
    void Release();
private:
    std::filesystem::path directory_;
    std::map<std::string,Image> images_;
    Texture2D composite_{};
    std::vector<CapeLayer> last_;
    Color lastColor_{};
    int lastStyle_=-1;
};

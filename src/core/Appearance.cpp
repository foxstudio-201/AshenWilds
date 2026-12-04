#include "core/Appearance.h"
#include <fstream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <string>

const PartMenu& OptionsFor(Part part) {
    static const PartMenu menus[]={
        {"Hair",{"Shaven","Original fringe","Side part","Swept fringe","Short braid","High knot","Short crop","Long layers","High ponytail","Twin tails","Angular fringe","Bob cut","Short layers","Side braid","Long straight fringe","Long swept layers","Half-up cascade","Twin braids"},1},
        {"Complexion",{"Natural","Freckles","Waymark","Cheek scar"},0},
        {"Eyes",{"Classic","Deep set","Wide"},18}, {"Nose",{"Classic","Button","Aquiline"},0},
        {"Top",{"Bare","Ranger tunic","Court doublet","Wayfarer coat"},9},
        {"Legwear",{"Travel shorts","Field trousers","Riding breeches"},12},
        {"Footwear",{"Bare feet","Trail boots","High greaves"},2},
        {"Eyewear",{"None","Reading frames","Brass goggles","Monocle"},5},
        {"Cloak",{"None","Short mantle","Pilgrim cloak","Split-tail cloak"},7},
        {"Ears",{"Human","Elf points","Long elf","Demon points","Swept horns"},0},
        {"Mouth",{"Soft smile","Straight","Grin","Frown","Open"},0},
        {"Brows",{"Natural","Fine","Strong","Arched"},0}
    };
    return menus[static_cast<int>(part)];
}
const std::vector<Dye>& PaletteFor(Part p) {
    static const std::vector<Dye> skin={
        {"Peach",{239,203,191,255}},{"Porcelain",{252,220,194,255}},{"Rose",{234,174,155,255}},
        {"Sand",{217,161,113,255}},{"Copper",{184,123,86,255}},{"Umber",{146,91,69,255}},
        {"Mahogany",{110,67,55,255}},{"Ebony",{78,53,48,255}}
    };
    static const std::vector<Dye> nose=[] {
        auto colors=skin; colors.insert(colors.begin(),{"Match skin",skin.front().color}); return colors;
    }();
    static const std::vector<Dye> dyes={
        {"Ink",{43,43,52,255}},{"Chestnut",{99,61,46,255}},{"Walnut",{119,81,56,255}},
        {"Copper",{178,99,58,255}},{"Wheat",{211,172,103,255}},{"Old gold",{219,180,101,255}},
        {"Ivory",{232,220,191,255}},{"Oxblood",{149,64,70,255}},{"Ember",{208,89,61,255}},
        {"Juniper",{61,113,94,255}},{"Lagoon",{59,152,159,255}},{"Cobalt",{65,96,156,255}},
        {"Slate",{102,121,138,255}},{"Silver",{174,178,181,255}},{"Amethyst",{133,96,163,255}},
        {"Heather",{185,124,164,255}},{"Leaf",{114,156,83,255}},{"Rose",{211,113,133,255}},{"Garnet",{124,32,42,255}}
    };
    return p==Part::Face || p==Part::Ears ? skin : p==Part::Nose ? nose : dyes;
}
Appearance::Appearance() {
    parts[static_cast<int>(Part::Hair)].style=1;
    for(int i=0;i<PartCount;++i) parts[i].dye=OptionsFor(static_cast<Part>(i)).defaultDye;
}
Color Appearance::ColorFor(Part p) const {
    const int rgb=(*this)[p].rgb;
    if(rgb>=0) return {static_cast<unsigned char>(rgb>>16),static_cast<unsigned char>(rgb>>8),static_cast<unsigned char>(rgb),255};
    if(p==Part::Nose && (*this)[p].dye==0) return ColorFor(Part::Face);
    return PaletteFor(p)[(*this)[p].dye].color;
}
bool Appearance::Load(const std::filesystem::path& file) {
    std::ifstream in(file);
    return Read(in);
}
bool Appearance::Read(std::istream& in) {
    std::string header;
    if(!std::getline(in >> std::ws,header) || header.size()!=10 || !header.starts_with("wayfarer ") || header.back()<'1' || header.back()>'4') return false;
    const int version=header.back()-'0';
    Appearance parsed;
    const int storedParts=version>=3?PartCount:9;
    for(int i=0;i<storedParts;++i) {
        auto p=static_cast<Part>(i);
        auto& c=parsed[p];
        if(!(in>>c.style>>c.dye) || c.style<0 || c.dye<0 ||
           c.style>=static_cast<int>(OptionsFor(p).styles.size()) || c.dye>=static_cast<int>(PaletteFor(p).size())) return false;
    }
    if(version>=2) {
        for(int i=0;i<storedParts;++i) if(!(in>>parsed.parts[i].rgb) || parsed.parts[i].rgb< -1 || parsed.parts[i].rgb>0xffffff) return false;
        if(version>=3) {int femaleFlag=0;if(!(in>>femaleFlag)||femaleFlag<0||femaleFlag>1)return false;parsed.female=femaleFlag!=0;}
        if(version>=4) for(float& size:parsed.chestSize)
            if(!(in>>size) || !std::isfinite(size) || size<.55f || size>1.45f) return false;
        size_t count;
        if(!(in>>count)) return false;
        for(size_t i=0;i<count;++i) {
            CapeLayer l;
            if(!(in>>std::quoted(l.asset)>>std::quoted(l.name)>>l.x>>l.y>>l.width>>l.angle>>l.opacity)) return false;
            if(l.asset.size()!=20 || l.asset.substr(16)!=".png" ||
               l.asset.substr(0,16).find_first_not_of("0123456789abcdef")!=std::string::npos ||
               !std::isfinite(l.x+l.y+l.width+l.angle+l.opacity) || l.width<.05f || l.width>2.f ||
               l.x<0 || l.x>1 || l.y<0 || l.y>1 || l.opacity<0 || l.opacity>1) return false;
            parsed.layers.push_back(std::move(l));
        }
    }
    *this=std::move(parsed);
    return true;
}
bool Appearance::Save(const std::filesystem::path& path) const {
    auto temp=path; temp+=".tmp";
    std::ofstream out(temp,std::ios::trunc);
    Write(out);
    out.close();
    if(!out) return false;
    std::error_code ec;
    std::filesystem::rename(temp,path,ec);
    return !ec;
}
void Appearance::Write(std::ostream& out) const {
    out<<"wayfarer 4\n";
    for(auto c:parts) out<<c.style<<' '<<c.dye<<'\n';
    for(auto c:parts) out<<c.rgb<<' ';
    out<<std::setprecision(9)<<'\n'<<int(female)<<' '<<chestSize[0]<<' '<<chestSize[1]<<' '<<layers.size()<<'\n';
    for(const auto& l:layers) out<<std::quoted(l.asset)<<' '<<std::quoted(l.name)<<' '<<l.x<<' '<<l.y<<' '
                                <<l.width<<' '<<l.angle<<' '<<l.opacity<<'\n';
}

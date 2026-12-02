#include "core/CharacterLibrary.h"
#include <fstream>
#include <iomanip>

int CharacterLibrary::GenderOption() const {
    if(gender=="Male" || gender=="male" || gender=="Nam" || gender=="nam") return 0;
    if(gender=="Female" || gender=="female" || gender=="Nữ" || gender=="nữ") return 1;
    return -1;
}

bool CharacterLibrary::Load(const std::filesystem::path& file) {
    std::ifstream in(file);
    CharacterLibrary next;
    std::string header;
    int count;
    if(!std::getline(in,header) || header!="ashen library 1" ||
       !(in>>std::quoted(next.name)>>std::quoted(next.age)>>std::quoted(next.gender)>>next.active>>count) ||
       next.name.empty() || next.name.size()>96 || next.age.size()>3 || next.gender.size()>96 ||
       count<0 || next.active<0 || (count ? next.active>=count : next.active!=0)) return false;
    for(int i=0;i<count;++i) {
        Appearance skin;
        if(!skin.Read(in)) return false;
        next.skins.push_back(std::move(skin));
    }
    *this=std::move(next);
    return true;
}
bool CharacterLibrary::Save(const std::filesystem::path& file) const {
    auto temp=file;temp+=".tmp";
    std::ofstream out(temp,std::ios::trunc);
    out<<"ashen library 1\n"<<std::quoted(name)<<' '<<std::quoted(age)<<' '<<std::quoted(gender)<<'\n'
       <<active<<' '<<skins.size()<<'\n';
    for(const auto& skin:skins) skin.Write(out);
    out.close();
    if(!out) return false;
    std::error_code ec;
    std::filesystem::rename(temp,file,ec);
    return !ec;
}

#include "core/UiText.h"
#include "raylib.h"
#include <string_view>

namespace {
// Columns are unmarked, grave, acute, hook, tilde and dot below.
constexpr std::u32string_view vowels[]={
    U"aàáảãạ",
    U"ăằắẳẵặ",
    U"âầấẩẫậ",
    U"eèéẻẽẹ",
    U"êềếểễệ",
    U"iìíỉĩị",
    U"oòóỏõọ",
    U"ôồốổỗộ",
    U"ơờớởỡợ",
    U"uùúủũụ",
    U"ưừứửữự",
    U"yỳýỷỹỵ",
    U"AÀÁẢÃẠ",
    U"ĂẰẮẲẴẶ",
    U"ÂẦẤẨẪẬ",
    U"EÈÉẺẼẸ",
    U"ÊỀẾỂỄỆ",
    U"IÌÍỈĨỊ",
    U"OÒÓỎÕỌ",
    U"ÔỒỐỔỖỘ",
    U"ƠỜỚỞỠỢ",
    U"UÙÚỦŨỤ",
    U"ƯỪỨỬỮỰ",
    U"YỲÝỶỸỴ"
};
int compose(int base,int mark){
    constexpr std::u32string_view tones=U" \u0300\u0301\u0309\u0303\u0323";
    for(auto row:vowels){
        auto column=row.find(char32_t(base));if(column==row.npos)continue;
        auto tone=tones.find(char32_t(mark));if(tone!=tones.npos && tone>0)return row[tone];
        char32_t target=0;
        if(mark==0x306){if(row[0]==U'a')target=U'ă';if(row[0]==U'A')target=U'Ă';}
        if(mark==0x302){
            constexpr std::u32string_view plain=U"aeoAEO",shaped=U"âêôÂÊÔ";
            auto pos=plain.find(row[0]);if(pos!=plain.npos)target=shaped[pos];
        }
        if(mark==0x31b){
            constexpr std::u32string_view plain=U"ouOU",shaped=U"ơưƠƯ";
            auto pos=plain.find(row[0]);if(pos!=plain.npos)target=shaped[pos];
        }
        for(auto next:vowels)if(next[0]==target)return next[column];
        break;
    }return 0;
}
void append(std::string& text,int code){
    int count=0;const char* bytes=CodepointToUTF8(code,&count);text.append(bytes,count);
}
bool combineLast(std::string& text,int code){
    if(text.empty()||code<0x300||code>0x36f)return false;
    size_t i=text.size()-1;while(i&&(static_cast<unsigned char>(text[i])&0xc0)==0x80)--i;
    int len=0;int combined=compose(GetCodepointNext(text.c_str()+i,&len),code);
    if(!combined)return false;text.resize(i);append(text,combined);return true;
}
}
bool UiCodepoint(int c){return (c>=32&&c<=126)||(c>=0xa1&&c<=0x1b0)||(c>=0x300&&c<=0x36f)||(c>=0x1ea0&&c<=0x1ef9);}
bool AppendUiCharacter(std::string& text,int code,int limit){
    if(combineLast(text,code))return true;
    if(GetCodepointCount(text.c_str())>=limit)return false;
    append(text,code);return true;
}
std::string NormalizeUiText(const std::string& text){
    std::string result;result.reserve(text.size());
    for(auto p=text.c_str();*p;){int len=0;int c=GetCodepointNext(p,&len);p+=len;
        if(!combineLast(result,c))append(result,c);}
    return result;
}

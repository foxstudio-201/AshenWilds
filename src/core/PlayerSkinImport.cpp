#include "core/PlayerSkinImport.h"
#include "cgltf.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#endif

namespace fs = std::filesystem;
namespace {
std::string extension(const fs::path& path) {
    auto ext=path.extension().string();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return char(std::tolower(c));});
    return ext;
}
std::string utf8(const fs::path& path) {
    auto bytes=path.u8string();
    return {bytes.begin(),bytes.end()};
}
fs::path sourceFile(fs::path path) {
    if(!fs::is_directory(path)) return path;
    std::vector<fs::path> found;
    for(const auto& dir:{path,path/"source"}) {
        if(!fs::is_directory(dir))continue;
        for(const auto& e:fs::directory_iterator(dir)) {
            auto ext=extension(e.path());
            if(e.is_regular_file() && (ext==".fbx"||ext==".glb"))found.push_back(e.path());
        }
    }
    if(found.size()!=1)throw std::runtime_error("Choose one FBX or GLB file inside the folder.");
    return found.front();
}
void validate(const fs::path& path) {
    constexpr size_t limit=128*1024*1024;
    auto size=fs::file_size(path);
    if(!size || size>limit)throw std::runtime_error("Skin must be smaller than 128 MiB.");
    std::vector<char> bytes(static_cast<size_t>(size));
    std::ifstream in(path,std::ios::binary);
    if(!in.read(bytes.data(),bytes.size()))throw std::runtime_error("Could not read the skin.");
    cgltf_options options{};
    cgltf_data* raw=nullptr;
    if(cgltf_parse(&options,bytes.data(),bytes.size(),&raw)!=cgltf_result_success)
        throw std::runtime_error("Invalid GLB file.");
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> doc(raw,cgltf_free);
    if(raw->file_type!=cgltf_file_type_glb || raw->buffers_count!=1 || raw->buffers[0].uri ||
       !raw->bin || raw->bin_size<raw->buffers[0].size || raw->skins_count!=1 || !raw->meshes_count)
        throw std::runtime_error("Use a self-contained GLB with one player skeleton.");
    raw->buffers[0].data=const_cast<void*>(raw->bin);
    if(cgltf_validate(raw)!=cgltf_result_success)throw std::runtime_error("Invalid GLB data.");
    for(size_t i=0;i<raw->images_count;++i)
        if(!raw->images[i].buffer_view)throw std::runtime_error("Embed all skin textures in the GLB.");
    auto& skin=raw->skins[0];
    if(skin.joints_count>255)throw std::runtime_error("Skin exceeds 255 bones.");
    std::set<std::string> bones,clips;
    std::set<cgltf_node*> ordered;
    for(size_t i=0;i<skin.joints_count;++i){
        auto* joint=skin.joints[i];
        bones.emplace(joint->name?joint->name:"");
        if(i && joint->parent && std::find(skin.joints,skin.joints+skin.joints_count,joint->parent)!=skin.joints+skin.joints_count && !ordered.contains(joint->parent))
            throw std::runtime_error("GLB joints must list parents before children.");
        ordered.insert(joint);
    }
    for(auto name:{"pelvis","head","hand.R","hand.L","foot.R","foot.L","forearm.R"})
        if(!bones.contains(name))throw std::runtime_error("GLB needs the game rig. Import a humanoid FBX to retarget it.");
    size_t poseCount=0;
    for(size_t i=0;i<raw->animations_count;++i) {
        auto& anim=raw->animations[i];
        clips.emplace(anim.name?anim.name:"");
        float duration=0;
        for(size_t j=0;j<anim.samplers_count;++j) {
            auto times=anim.samplers[j].input;
            float end=0;
            if(!times->count || !cgltf_accessor_read_float(times,times->count-1,&end,1) || !std::isfinite(end) || end<0 || end>300)
                throw std::runtime_error("Invalid animation duration.");
            duration=std::max(duration,end);
        }
        poseCount+=(1+size_t(duration/.017f))*skin.joints_count;
        if(poseCount>4000000)throw std::runtime_error("Skin animation library is too large.");
    }
    for(auto name:{"Idle","WalkForward","RunForward"})
        if(!clips.contains(name))throw std::runtime_error("GLB needs Idle, WalkForward and RunForward clips.");
    for(size_t i=0;i<raw->meshes_count;++i)for(size_t j=0;j<raw->meshes[i].primitives_count;++j){
        auto& p=raw->meshes[i].primitives[j];
        auto attribute=[&](cgltf_attribute_type type)->cgltf_accessor*{
            for(size_t k=0;k<p.attributes_count;++k)if(p.attributes[k].type==type && p.attributes[k].index==0)return p.attributes[k].data;
            return nullptr;
        };
        auto pos=attribute(cgltf_attribute_type_position);
        auto joints=attribute(cgltf_attribute_type_joints);
        auto weights=attribute(cgltf_attribute_type_weights);
        if(p.type!=cgltf_primitive_type_triangles||!pos||pos->count>65535||!joints||!weights)
            throw std::runtime_error("Each skin mesh needs weighted triangles and at most 65535 vertices.");
    }
}
#ifdef _WIN32
fs::path blenderPath() {
    wchar_t found[32768]{};
    if(SearchPathW(nullptr,L"blender.exe",nullptr,DWORD(std::size(found)),found,nullptr))return found;
    if(!GetEnvironmentVariableW(L"ProgramFiles",found,DWORD(std::size(found))))return {};
    fs::path folder=fs::path(found)/"Blender Foundation";
    std::error_code ec;
    fs::path best;
    for(const auto& e:fs::directory_iterator(folder,ec)){
        auto exe=e.path()/"blender.exe";
        if(fs::is_regular_file(exe,ec) && exe>best)best=exe;
    }
    return best;
}
void convert(const fs::path& src,const fs::path& output,const fs::path& game) {
    auto blender=blenderPath();
    if(blender.empty())throw std::runtime_error("Install Blender to import FBX, or choose an animated game GLB.");
    auto quoted=[](const fs::path& p){return L"\""+p.wstring()+L"\"";};
    auto script=game/"tools/import_player_skin.py";
    if(!fs::is_regular_file(script))throw std::runtime_error("The skin converter is missing.");
    auto command=quoted(blender)+L" -b --factory-startup --disable-autoexec --python-exit-code 1 -P "+quoted(script)
        +L" -- "+quoted(src)+L" "+quoted(output)+L" "+quoted(game/"assets/models/player.glb");
    STARTUPINFOW start{};start.cb=sizeof(start);
    PROCESS_INFORMATION process{};
    if(!CreateProcessW(blender.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&process))
        throw std::runtime_error("Could not start Blender.");
    CloseHandle(process.hThread);
    DWORD status=1;
    WaitForSingleObject(process.hProcess,INFINITE);
    GetExitCodeProcess(process.hProcess,&status);
    CloseHandle(process.hProcess);
    if(status!=0){
        std::ifstream report(output.parent_path()/"error.txt");
        std::string message;
        if(std::getline(report,message)&&!message.empty())throw std::runtime_error(message);
        throw std::runtime_error("FBX conversion failed. Check the rig and textures.");
    }
}
#else
void convert(const fs::path&,const fs::path&,const fs::path&){throw std::runtime_error("Import an animated game GLB on this platform.");}
#endif
}

fs::path ChoosePlayerSkin(void* owner) {
#ifdef _WIN32
    std::array<wchar_t,32768> path{};
    OPENFILENAMEW box{};box.lStructSize=sizeof(box);box.hwndOwner=static_cast<HWND>(owner);
    box.lpstrFile=path.data();box.nMaxFile=DWORD(path.size());
    box.lpstrFilter=L"Player skin (FBX, GLB)\0*.fbx;*.glb\0";
    box.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
    if(GetOpenFileNameW(&box))return path.data();
#else
    (void)owner;
#endif
    return {};
}

SkinImportResult ImportPlayerSkin(fs::path source,const fs::path& library,const fs::path& game) {
    fs::path staged;
    struct Cleanup{fs::path& p;~Cleanup(){std::error_code ec;if(!p.empty())fs::remove_all(p,ec);}} cleanup{staged};
    try{
        source=fs::absolute(sourceFile(source));
        auto ext=extension(source);
        if(ext!=".fbx"&&ext!=".glb")throw std::runtime_error("Choose an FBX or GLB player skin.");
        if(!fs::is_regular_file(source))throw std::runtime_error("Could not read the skin.");
        fs::create_directories(library);
        auto nonce=std::chrono::steady_clock::now().time_since_epoch().count();
        auto work=library/(".import-"+std::to_string(nonce));
        if(!fs::create_directory(work))throw std::runtime_error("Another import is in progress.");
        staged=work;
        auto output=staged/"player.glb";
        if(ext==".fbx")convert(source,output,game);
        else fs::copy_file(source,output);
        validate(output);
        std::ifstream data(output,std::ios::binary);
        uint64_t hash=14695981039346656037ULL;
        std::array<char,32768> block;
        while(data){data.read(block.data(),block.size());for(std::streamsize i=0;i<data.gcount();++i)hash=(hash^static_cast<unsigned char>(block[i]))*1099511628211ULL;}
        if(!data.eof())throw std::runtime_error("Could not read the skin.");
        data.close();
        std::ostringstream id;id<<"skin-"<<std::hex<<hash;
        auto name=std::ofstream(staged/"name.txt",std::ios::binary);
        name<<utf8(source.stem())<<'\n';name.close();
        if(!name)throw std::runtime_error("Could not save the skin.");
        auto installed=library/id.str();
        std::error_code ec;
        fs::rename(staged,installed,ec);
        if(!ec)staged.clear();
        else if(!fs::is_regular_file(installed/"player.glb"))throw fs::filesystem_error("Install skin",ec);
        return {id.str(),{}};
    }catch(const fs::filesystem_error&){return {{},"Could not access the skin folder."};}
     catch(const std::exception& e){return {{},e.what()};}
}

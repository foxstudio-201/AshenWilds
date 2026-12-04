#include "render/HeldPoseProfile.h"
#include "raymath.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <unordered_map>

namespace wilds {
namespace {
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;
const fs::path folder = "assets/models/items/held_poses";
const HeldPoseOffset neutral{MatrixIdentity(), false};

// Files use translation (XYZ in game axes) and a unit quaternion (XYZW).
std::optional<HeldPoseOffset> readOffset(std::istream& input, const char* expected){
    std::string label;
    Vector3 p{};
    Quaternion q{};
    if(!(input >> label >> p.x >> p.y >> p.z >> q.x >> q.y >> q.z >> q.w) ||
       label != expected || !std::isfinite(Vector3Length(p)) ||
       !(std::abs(QuaternionLength(q)-1.f) < .001f)) return {};
    auto matrix = QuaternionToMatrix(QuaternionNormalize(q));
    matrix.m12=p.x; matrix.m13=p.y; matrix.m14=p.z;
    const bool moved=p.x!=0 || p.y!=0 || p.z!=0 || q.x!=0 || q.y!=0 || q.z!=0;
    return HeldPoseOffset{matrix,moved};
}

struct Profile {
    fs::path path;
    Clock::time_point nextCheck{};
    std::optional<fs::file_time_type> modified;
    HeldPoseOffset first=neutral, third=neutral;

    void refresh(bool wrist){
        const auto now=Clock::now();
        if(now < nextCheck) return;
        nextCheck=now + std::chrono::milliseconds(750);
        std::error_code err;
        const auto stamp=fs::last_write_time(path,err);
        if(err){
            if(err==std::errc::no_such_file_or_directory){
                modified.reset(); first=third=neutral;
            }
            return;
        }
        if(modified && *modified==stamp) return;
        modified=stamp;
        std::ifstream input(path);
        auto a=readOffset(input,wrist?"wrist":"first");
        auto b=wrist?std::optional{neutral}:readOffset(input,"third");
        std::string trailing;
        if(!a || !b || input>>trailing){
            TraceLog(LOG_WARNING,"HELD POSE: invalid transforms in %s",path.string().c_str());
            return;
        }
        first=*a; third=*b;
    }
};
}
HeldPoseOffset ItemGripOffset(int item,bool firstPerson){
    static Profile common{folder/"default.pose"};
    common.refresh(false);
    static std::unordered_map<int,Profile> profiles;
    auto [it,added]=profiles.try_emplace(item);
    auto& profile=it->second;
    if(added) profile.path=folder/(std::to_string(item)+".pose");
    profile.refresh(false);
    const auto local=firstPerson?profile.first:profile.third;
    const auto shared=firstPerson?common.first:common.third;
    if(!shared.active)return local;
    if(!local.active)return shared;
    return {MatrixMultiply(local.matrix,shared.matrix),true};
}
HeldPoseOffset FirstPersonWristOffset(){
    static Profile profile{folder/"wrist.pose"};
    profile.refresh(true);
    return profile.first;
}
}

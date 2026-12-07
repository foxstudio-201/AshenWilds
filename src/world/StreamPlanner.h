#pragma once
#include <cstdint>
#include <memory>

namespace wilds {
class StreamPlanner {
public:
    using Sample = int (*)(int64_t context,int x,int z);
    StreamPlanner(int64_t seed,int64_t context,Sample sample,bool worldProfile);
    ~StreamPlanner();
    StreamPlanner(const StreamPlanner&)=delete;
    StreamPlanner& operator=(const StreamPlanner&)=delete;
    void Columns(int x,int z,int width,int step,int* values) const;
private:
    void* engine_;
};
}

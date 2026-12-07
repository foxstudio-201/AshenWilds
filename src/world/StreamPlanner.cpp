#include "world/StreamPlanner.h"
#include <filesystem>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace wilds {
namespace {
struct Runtime {
#ifdef _WIN32
    HMODULE library=LoadLibraryW(std::filesystem::absolute("assets/worldgen/streams/win64/ashenstreams.dll").c_str());
    auto symbol(const char* name){return library?GetProcAddress(library,name):nullptr;}
#else
    void* library=dlopen("assets/worldgen/streams/libashenstreams.so",RTLD_NOW|RTLD_LOCAL);
    auto symbol(const char* name){return library?dlsym(library,name):nullptr;}
#endif
    template<class T>T entry(const char* name){
        auto address=symbol(name);
        if(!address)throw std::runtime_error(std::string("StreamsReflowing runtime unavailable: ")+name);
        return reinterpret_cast<T>(address);
    }
    void* isolate=nullptr;
    using Attach=int(*)(void*,void**);
    using Detach=int(*)(void*);
    Attach attach=entry<Attach>("graal_attach_thread");
    Detach detach=entry<Detach>("graal_detach_thread");
    using Create=void*(*)(void*,int64_t,int64_t,StreamPlanner::Sample);
    using Close=void(*)(void*,void*);
    using Columns=int(*)(void*,void*,int,int,int,int,int*);
    Create create=entry<Create>("ashen_stream_create");
    Create createWorld=entry<Create>("ashen_stream_create_world");
    Close close=entry<Close>("ashen_stream_close");
    Columns columns=entry<Columns>("ashen_stream_columns");
    Runtime(){
        void* thread=nullptr;
        if(entry<int(*)(void*,void**,void**)>("graal_create_isolate")(nullptr,&isolate,&thread))
            throw std::runtime_error("Cannot start StreamsReflowing");
        detach(thread);
    }
    static Runtime& instance(){
        // Shared by terrain workers until the final thread exits.
        static Runtime* runtime=new Runtime;
        return *runtime;
    }
    void* thread(){
        struct Attachment {
            Runtime& runtime;
            void* handle=nullptr;
            explicit Attachment(Runtime& r):runtime(r){
                if(r.attach(r.isolate,&handle))throw std::runtime_error("Cannot attach terrain worker");
            }
            ~Attachment(){runtime.detach(handle);}
        };
        thread_local Attachment attached(*this);
        return attached.handle;
    }
};
}
StreamPlanner::StreamPlanner(int64_t seed,int64_t context,Sample sample,bool worldProfile){
    auto& rt=Runtime::instance();
    engine_=(worldProfile?rt.createWorld:rt.create)(rt.thread(),seed,context,sample);
    if(!engine_)throw std::runtime_error("Cannot create StreamsReflowing planner");
}
StreamPlanner::~StreamPlanner(){
    auto& rt=Runtime::instance();
    rt.close(rt.thread(),engine_);
}
void StreamPlanner::Columns(int x,int z,int width,int step,int* values) const{
    auto& rt=Runtime::instance();
    if(rt.columns(rt.thread(),engine_,x,z,width,step,values)<0)
        throw std::runtime_error("StreamsReflowing could not plan terrain columns");
}
}

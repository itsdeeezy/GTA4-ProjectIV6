#pragma once
// Render owner drives this from afterPresent only. One running job OR one
// ready/cached item OR a live item in Dlss. Never call NGX from both threads.
#include <windows.h>
#include <cstdint>
#include <thread>
#include <memory>
#include <utility>
namespace iv6rt { namespace sr_flight {
struct Key {
    uint64_t adapter{};
    unsigned w{},h{},ow{},oh{},model{};
    bool operator==(const Key& b) const noexcept {
        return adapter==b.adapter && w==b.w && h==b.h && ow==b.ow && oh==b.oh && model==b.model;
    }
};
enum class Status { missing, pending, ready, unavailable };
template<class T>
struct One {
    One()=default;
    One(const One&)=delete;
    One& operator=(const One&)=delete;
    ~One(){clear();}
    // A zero-timeout OS poll avoids waiting even for CRT thread teardown.
    Status probe(const Key& requested){
        if(task_.joinable()){
            if(WaitForSingleObject(task_.native_handle(),0)!=WAIT_OBJECT_0)return Status::pending;
            task_.join();
        }
        if(!valid_||!(requested==key_))return Status::missing;
        return item_?Status::ready:Status::unavailable;
    }
    template<class Build> bool start(const Key& key,Build build){
        if(task_.joinable())return false;
        key_=key;valid_=true;
        try {
            task_=std::thread([this,key,make=std::move(build)]() mutable {
                // Dispose of a different inactive mode first. Shutdown and
                // initialization of the NGX device cannot overlap.
                item_.reset();
                try {item_=make(key);}catch(...){item_.reset();}
            });
            return true;
        }catch(...){item_.reset();return false;}
    }
    std::unique_ptr<T> take(const Key& key) {
        if(probe(key)!=Status::ready)return {};
        valid_=false;
        return std::move(item_);
    }
    bool keep(const Key& key,std::unique_ptr<T>& live){
        if(task_.joinable()||item_||!live)return false;
        key_=key;valid_=true;item_=std::move(live);return true;
    }
    void forgetFailure(){
        if(!task_.joinable()&&!item_)valid_=false;
    }
    // Called before Reset/ResetEx or device destruction. Never detach an
    // in-flight vendor call into a renderer that may unload its libraries.
    void clear(){
        if(task_.joinable())task_.join();
        item_.reset();valid_=false;
    }
private:
    std::unique_ptr<T> item_{};
    std::thread task_{};
    bool valid_{};
    Key key_{};
};
}}

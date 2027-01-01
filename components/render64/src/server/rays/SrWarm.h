#pragma once
#include "Sr.hpp"
#include "SrFlight.h"
#include <string>
#include <chrono>

namespace iv6rt {
namespace sr_flight {
inline bool enabled() noexcept {
    static const bool yes=[](){char b[4]{};return !(GetEnvironmentVariableA("IV6_SR_ASYNC",b,4)==1&&b[0]=='0');}();
    return yes;
}
inline unsigned model() noexcept {
#ifdef IV6_RAYS_LIVE
    char b[16]{};DWORD n=GetEnvironmentVariableA("IV6_DLSS_MODEL",b,16);
    if(n&&n<16)return unsigned(atoi(b));
#endif
    return 0;
}
inline uint64_t bits(LUID id) noexcept {uint64_t b=0;memcpy(&b,&id,sizeof b);return b;}
using Clock=std::chrono::steady_clock;
inline void elapsed(FILE* log,const char* phase,Clock::time_point since) noexcept {
    if(!log)return;
    const double dt=std::chrono::duration<double,std::milli>(Clock::now()-since).count();
    fprintf(log,"[SR switch] %s %.3f ms thread %lu\n",phase,dt,GetCurrentThreadId());
    fflush(log);
}
struct Timer {
    FILE* log;
    const char* phase;
    Clock::time_point since=Clock::now();
    ~Timer(){elapsed(log,phase,since);}
};

// Owns no D3D9, DXVK or game references. The private queue is discarded
// before publication. Real render work retains the normal Card queue.
struct Warmed {
    Key key;
    ComPtr<ID3D12Device5> device;
    Sr feature; // release/shutdown before dropping the device
    bool matches(ID3D12Device5* d,UINT w,UINT h,UINT ow,UINT oh) const {
        if(!d||!(key==Key{bits(d->GetAdapterLuid()),w,h,ow,oh,model()}))return false;
        ComPtr<IUnknown> owner,live;
        return SUCCEEDED(device.As(&owner))&&SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&live)))
            &&live.Get()==owner.Get();
    }
    // A zero-motion, mid-grey, reversed-Z test input. No swapchain or capture.
    // Scratch pictures are independent of DXVK, even if a reset is requested.
    struct Scratch {
        ComPtr<ID3D12Resource> input[3],output;
        ComPtr<ID3D12DescriptorHeap> views;
        bool create(ID3D12Device5* d,ID3D12GraphicsCommandList4* cmd,const Key& k){
            D3D12_DESCRIPTOR_HEAP_DESC desc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV,3};
            if(FAILED(d->CreateDescriptorHeap(&desc,IID_PPV_ARGS(&views))))return false;
            auto cpu=views->GetCPUDescriptorHandleForHeapStart();
            const UINT stride=d->GetDescriptorHandleIncrementSize(desc.Type);
            D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC r{};r.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            r.Width=k.w;r.Height=k.h;r.DepthOrArraySize=1;r.MipLevels=1;r.SampleDesc.Count=1;
            r.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            const DXGI_FORMAT formats[]={DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT};
            const float clears[][4]={{.42f,.42f,.42f,1.f},{.5f,0,0,0},{0,0,0,0}};
            D3D12_RESOURCE_BARRIER b[3]{};
            for(UINT i=0;i<3;++i){
                r.Format=formats[i];
                if(FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&r,
                    D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&input[i]))))return false;
                d->CreateRenderTargetView(input[i].Get(),nullptr,cpu);
                cmd->ClearRenderTargetView(cpu,clears[i],0,nullptr);
                b[i]=turn(input[i].Get(),D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
                cpu.ptr+=stride;
            }
            cmd->ResourceBarrier(3,b);
            return texture(d,k.ow,k.oh,DXGI_FORMAT_R8G8B8A8_UNORM,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,output);
        }
    };
    bool prepare(const std::wstring& path,const std::wstring& cache,FILE* log){
        Timer timer{log,"worker total"};
        LUID id{};memcpy(&id,&key.adapter,sizeof id);
        ComPtr<IDXGIFactory4> factory;
        ComPtr<IDXGIAdapter1> adapter;
        if(FAILED(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)))||
           FAILED(factory->EnumAdapterByLuid(id,IID_PPV_ARGS(&adapter))))return false;
        DXGI_ADAPTER_DESC1 desc{};
        if(FAILED(adapter->GetDesc1(&desc))||desc.VendorId!=0x10de||desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)return false;
        if(FAILED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_12_0,IID_PPV_ARGS(&device))))return false;
        ComPtr<ID3D12CommandQueue> queue;
        ComPtr<ID3D12CommandAllocator> alloc;
        ComPtr<ID3D12GraphicsCommandList4> cmd;
        ComPtr<ID3D12Fence> fence;
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
        if(FAILED(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)))||
           FAILED(device->CreateCommandAllocator(q.Type,IID_PPV_ARGS(&alloc)))||
           FAILED(device->CreateCommandList(0,q.Type,alloc.Get(),nullptr,IID_PPV_ARGS(&cmd)))||
           FAILED(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence))))return false;
        elapsed(log,"worker device",timer.since);
        feature.model=key.model;
        if(!feature.init(device.Get(),cmd.Get(),path.c_str(),key.w,key.h,key.ow,key.oh,log,cache.c_str()))return false;
        Scratch scratch;
        {
            Timer stage{log,"worker first evaluation recording"};
            if(!scratch.create(device.Get(),cmd.Get(),key))return false;
            FrameInfo f{};f.dtMs=16.667f;f.reset=true;
            if(!feature.evaluate(cmd.Get(),f,scratch.input[0].Get(),scratch.input[1].Get(),
                scratch.input[2].Get(),scratch.output.Get()))return false;
            if(FAILED(cmd->Close()))return false;
        }
        Timer fenceTime{log,"worker submit and wait"};
        ID3D12CommandList* lists[]={cmd.Get()};
        queue->ExecuteCommandLists(1,lists);
        // Only the private worker waits. Never free a live submission just
        // because an arbitrary delay expired. Device loss terminates the wait.
        bool warned=false,signalled=false;
        for(;;){
            if(!signalled)signalled=SUCCEEDED(queue->Signal(fence.Get(),1));
            const UINT64 done=fence->GetCompletedValue();
            if(done==UINT64_MAX||FAILED(device->GetDeviceRemovedReason()))return false;
            if(signalled&&done>=1)break;
            if(!warned&&Clock::now()-fenceTime.since>std::chrono::seconds(4)){
                elapsed(log,"worker still waiting for private fence",fenceTime.since);warned=true;
            }
            Sleep(1);
        }
        feature.restartHistory();
        return true;
    }
};
} }

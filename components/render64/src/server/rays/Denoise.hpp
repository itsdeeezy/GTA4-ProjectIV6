#pragma once
// Two in-flight slots, one ordered direct queue. Caller waits for a slot before
// reuse, and for the whole queue before close. The result is borrowed this frame.
#include "FrameInfo.hpp"
#include <d3d12.h>
#include <wrl/client.h>
#include <cstdio>
#include <cmath>
#include <initializer_list>
namespace iv6rt {
struct Denoise {
private:
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D12Device5> device;
    Ptr<ID3D12RootSignature> root;
    Ptr<ID3D12PipelineState> pso;
    Ptr<ID3D12DescriptorHeap> heap;
    Ptr<ID3D12Resource> lightHistory[2], geometry[2];
    FILE* log=nullptr;
    UINT width=0,height=0,stride=0,writeSlot=0;
    float prevX=0,prevY=0;
    uint64_t last=0;
    bool valid=false;
    bool fail(const char* what,HRESULT hr=E_INVALIDARG) noexcept {
        valid=false;
        if(log){std::fprintf(log,"IV6 Denoise %s failed %08lx\n",what,static_cast<unsigned long>(hr));std::fflush(log);}
        return false;
    }
    static constexpr D3D12_RESOURCE_STATES readState=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    static constexpr D3D12_RESOURCE_STATES writeState=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
public:
    Denoise()=default;
    Denoise(const Denoise&)=delete;
    Denoise& operator=(const Denoise&)=delete;
    void close() noexcept {
        for(auto& v:lightHistory)v.Reset();
        for(auto& v:geometry)v.Reset();
        pso.Reset();heap.Reset();root.Reset();device.Reset();
        log=nullptr;valid=false;writeSlot=0;prevX=prevY=0;last=0;
    }
    bool init(ID3D12Device5* gpu,UINT w,UINT h,FILE* file) noexcept {
        if(device)return fail("already initialized");
        log=file;
        if(!gpu||!w||!h||w>16384||h>16384)return fail("dimensions");
        device=gpu;width=w;height=h;
        D3D12_DESCRIPTOR_RANGE ranges[2]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,6,0,0,0},
                                          {D3D12_DESCRIPTOR_RANGE_TYPE_UAV,2,0,0,6}};
        D3D12_ROOT_PARAMETER params[2]={};
        params[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[0].DescriptorTable={2,ranges};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants={0,0,8};
        D3D12_ROOT_SIGNATURE_DESC desc={2,params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        Ptr<ID3DBlob> blob,err;
        HRESULT hr=D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&err);
        if(FAILED(hr))return fail("serialize",hr);
        hr=gpu->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root));
        if(FAILED(hr))return fail("root signature",hr);
        D3D12_DESCRIPTOR_HEAP_DESC dh={D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,24,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};
        hr=gpu->CreateDescriptorHeap(&dh,IID_PPV_ARGS(&heap));
        if(FAILED(hr))return fail("descriptor heap",hr);
        stride=gpu->GetDescriptorHandleIncrementSize(dh.Type);
        D3D12_HEAP_PROPERTIES hp={};hp.Type=D3D12_HEAP_TYPE_DEFAULT;hp.CreationNodeMask=hp.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC texture={};
        texture.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texture.Width=w;texture.Height=h;texture.MipLevels=texture.DepthOrArraySize=1;
        texture.SampleDesc.Count=1;texture.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        texture.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        for(UINT i=0;i<4;i++){
            auto& item=i<2?geometry[i]:lightHistory[i-2];
            hr=gpu->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&texture,readState,nullptr,IID_PPV_ARGS(&item));
            if(FAILED(hr))return fail("history allocation",hr);
        }
        #include "denoise/Filter.inc"
        D3D12_COMPUTE_PIPELINE_STATE_DESC cp={};
        cp.pRootSignature=root.Get();cp.CS={iv6DenoiseCode,sizeof(iv6DenoiseCode)};
        hr=gpu->CreateComputePipelineState(&cp,IID_PPV_ARGS(&pso));
        if(FAILED(hr))return fail("pipeline",hr);
        return true;
    }
    ID3D12Resource* record(ID3D12GraphicsCommandList4* cmd,const FrameInfo& f,
        ID3D12Resource* light,ID3D12Resource* distance,ID3D12Resource* normal,ID3D12Resource* motion) noexcept {
        if(!pso||!cmd||f.slot>2||!std::isfinite(f.jitterX)||!std::isfinite(f.jitterY)){
            fail("invalid frame");return nullptr;
        }
        const UINT next=writeSlot,prev=1-next;
        ID3D12Resource* src[]={light,distance,normal,motion,lightHistory[prev].Get(),geometry[prev].Get()};
        const DXGI_FORMAT fmt[]={DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16_FLOAT};
        for(UINT i=0;i<4;++i){
            if(!src[i]){fail("null input");return nullptr;}
            auto d=src[i]->GetDesc();
            if(d.Width!=width||d.Height!=height||d.Format!=fmt[i]||d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||
               d.DepthOrArraySize!=1||d.SampleDesc.Count!=1||(d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)){
                fail("input format or size");return nullptr;
            }
        }
        auto cpu=heap->GetCPUDescriptorHandleForHeapStart();
        auto gpu=heap->GetGPUDescriptorHandleForHeapStart();
        cpu.ptr+=stride*8*f.slot;gpu.ptr+=stride*8*f.slot;
        for(auto* tex:src){device->CreateShaderResourceView(tex,nullptr,cpu);cpu.ptr+=stride;}
        ID3D12Resource* dst[]={lightHistory[next].Get(),geometry[next].Get()};
        D3D12_RESOURCE_BARRIER barriers[2]={};
        for(UINT i=0;i<2;i++){
            device->CreateUnorderedAccessView(dst[i],nullptr,nullptr,cpu);cpu.ptr+=stride;
            barriers[i].Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barriers[i].Transition={dst[i],D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,readState,writeState};
        }
        const bool contiguous=valid&&!f.reset&&f.frame==last+1&&f.dtMs>0&&f.dtMs<100;
        struct Params{UINT w,h,use;float keep,x,y,scale,pad;};
        static_assert(sizeof(Params)==32);
        float scale=(f.fovY>.05f&&f.fovY<3.1f)?8.f*std::tan(f.fovY*.5f)/float(height):.012f;
        const Params args={width,height,UINT(contiguous),contiguous?std::exp(-f.dtMs/90.f):0.f,
            prevX-f.jitterX,prevY-f.jitterY,scale<.009f?.009f:(scale>.05f?.05f:scale),0};
        cmd->ResourceBarrier(2,barriers);
        auto* tables=heap.Get();cmd->SetDescriptorHeaps(1,&tables);
        cmd->SetComputeRootSignature(root.Get());cmd->SetPipelineState(pso.Get());
        cmd->SetComputeRootDescriptorTable(0,gpu);
        cmd->SetComputeRoot32BitConstants(1,8,&args,0);
        cmd->Dispatch((width+7)/8,(height+7)/8,1);
        for(auto& b:barriers){b.Transition.StateBefore=writeState;b.Transition.StateAfter=readState;}
        cmd->ResourceBarrier(2,barriers);
        valid=true;last=f.frame;prevX=f.jitterX;prevY=f.jitterY;writeSlot=prev;
        return dst[0];
    }
};
}

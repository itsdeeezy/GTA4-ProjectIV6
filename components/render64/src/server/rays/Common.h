#pragma once
// Ray tracing of Project IV6, inside the 64-bit renderer. Direct3D 12 on the same card as DXVK.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <unordered_map>
#include <map>
#include <algorithm>
#include <memory>
#include "LightPage.h"
namespace iv6rt {
using Microsoft::WRL::ComPtr;
constexpr UINT FLIGHT=3;      // pictures the card may be behind
// The same for every module. World: GTA, z up, metres. clip = float4(p,1) * viewProj.
struct FrameInfo {
 uint64_t frame=0;uint32_t slot=0;
 float viewProj[16]{},prevViewProj[16]{},eye[3]{},nearZ=0,farZ=0,fovY=0,jitterX=0,jitterY=0,dtMs=0;
 bool reset=true;
};
inline D3D12_RESOURCE_BARRIER turn(ID3D12Resource* r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){
 D3D12_RESOURCE_BARRIER x{};x.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;x.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a,b};return x;
}
inline D3D12_RESOURCE_BARRIER settle(ID3D12Resource* r=nullptr){D3D12_RESOURCE_BARRIER x{};x.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;x.UAV.pResource=r;return x;}
inline bool buffer(ID3D12Device* d,UINT64 bytes,D3D12_HEAP_TYPE heap,D3D12_RESOURCE_STATES state,bool uav,ComPtr<ID3D12Resource>& out){
 D3D12_HEAP_PROPERTIES h{};h.Type=heap;D3D12_RESOURCE_DESC r{};r.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;r.Width=bytes;r.Height=1;r.DepthOrArraySize=1;r.MipLevels=1;r.SampleDesc.Count=1;
 r.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;if(uav)r.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
 return SUCCEEDED(d->CreateCommittedResource(&h,D3D12_HEAP_FLAG_NONE,&r,state,nullptr,IID_PPV_ARGS(&out)));
}
inline bool texture(ID3D12Device* d,UINT w,UINT h,DXGI_FORMAT f,D3D12_RESOURCE_STATES state,ComPtr<ID3D12Resource>& out,bool shared=false){
 D3D12_HEAP_PROPERTIES p{};p.Type=D3D12_HEAP_TYPE_DEFAULT;D3D12_RESOURCE_DESC r{};r.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;r.Width=w;r.Height=h;r.DepthOrArraySize=1;r.MipLevels=1;r.Format=f;r.SampleDesc.Count=1;
 r.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;if(shared)r.Flags|=D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
 return SUCCEEDED(d->CreateCommittedResource(&p,shared?D3D12_HEAP_FLAG_SHARED:D3D12_HEAP_FLAG_NONE,&r,state,nullptr,IID_PPV_ARGS(&out)));
}
}

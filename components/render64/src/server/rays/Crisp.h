#pragma once
// The last touch on a DLSS picture (Crisp.hlsl). [Winter] Sharpness=0..5, 3 is the start, 0 leaves it out. SteadyPicture=0: restless edges and windows are not held.
#include "CrispCode.inc"
namespace iv6rt {
struct Crisp {
 ComPtr<ID3D12RootSignature> root;ComPtr<ID3D12PipelineState> ps;ComPtr<ID3D12DescriptorHeap> heap;ComPtr<ID3D12Resource> soft,keep[4];UINT mw=0,mh=0,turnNo=0,unit=0;bool fresh=true;float steady=1;UINT w=0,h=0,turns=0;float much=0;bool good=false;wchar_t ini[MAX_PATH]{};
 void look(){if(turns++%90)return;const int v=(int)GetPrivateProfileIntW(L"Winter",L"Sharpness",3,ini);static const float how[6]={0,.2f,.35f,.5f,.75f,1};much=how[v<0?0:v>5?5:v];steady=GetPrivateProfileIntW(L"Winter",L"SteadyPicture",1,ini)?1.f:0.f;}
 bool on()const{return good&&(much>0||steady>0);}
 void init(ID3D12Device* d,ID3D12Resource* out,ID3D12Resource* motion){
  const auto o=out->GetDesc();w=UINT(o.Width);h=o.Height;GetModuleFileNameW(nullptr,ini,MAX_PATH);for(int i=0;i<2;i++)if(wchar_t* q=wcsrchr(ini,L'\\'))*q=0;wcscat_s(ini,L"\\VIWinter\\VIWinter.ini");
  D3D12_RESOURCE_DESC r{};r.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;r.Width=w;r.Height=h;r.DepthOrArraySize=r.MipLevels=1;r.SampleDesc.Count=1;r.Format=DXGI_FORMAT_R8G8B8A8_UNORM;r.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
  D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_DEFAULT};if(FAILED(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&r,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&soft))))return;
  const auto md=motion->GetDesc();mw=UINT(md.Width);mh=md.Height;r.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;for(auto& k:keep)if(FAILED(d->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&r,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&k))))return;
  D3D12_DESCRIPTOR_RANGE g[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,4,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,3,0,0,4}};D3D12_ROOT_PARAMETER a[2]{};a[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;a[0].DescriptorTable={2,g};a[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;a[1].Constants={0,0,8};D3D12_STATIC_SAMPLER_DESC sm{};sm.Filter=D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;sm.AddressU=sm.AddressV=sm.AddressW=D3D12_TEXTURE_ADDRESS_MODE_CLAMP;sm.MaxLOD=D3D12_FLOAT32_MAX;sm.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
  D3D12_ROOT_SIGNATURE_DESC q{2,a,1,&sm,D3D12_ROOT_SIGNATURE_FLAG_NONE};ComPtr<ID3DBlob> b,e;if(FAILED(D3D12SerializeRootSignature(&q,D3D_ROOT_SIGNATURE_VERSION_1,&b,&e))||FAILED(d->CreateRootSignature(0,b->GetBufferPointer(),b->GetBufferSize(),IID_PPV_ARGS(&root))))return;
  D3D12_COMPUTE_PIPELINE_STATE_DESC c{};c.pRootSignature=root.Get();c.CS={iv6Crisp,sizeof(iv6Crisp)};if(FAILED(d->CreateComputePipelineState(&c,IID_PPV_ARGS(&ps))))return;
  D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,14,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};if(FAILED(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap))))return;
  // two sets of seven: what one picture writes, the next one reads
  auto t=heap->GetCPUDescriptorHandleForHeapStart();unit=d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  for(UINT i=0;i<2;i++){ID3D12Resource* in[4]{soft.Get(),motion,keep[i].Get(),keep[2+i].Get()};for(auto* x:in){d->CreateShaderResourceView(x,nullptr,t);t.ptr+=unit;}ID3D12Resource* to[3]{out,keep[1-i].Get(),keep[3-i].Get()};for(auto* x:to){d->CreateUnorderedAccessView(x,nullptr,nullptr,t);t.ptr+=unit;}}
  good=true;
 }
 // soft: written by DLSS, as unordered access. out is in the same state before and after.
 void work(ID3D12GraphicsCommandList* l,bool anew){
  const UINT i=turnNo++&1;const auto U=D3D12_RESOURCE_STATE_UNORDERED_ACCESS,R=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
  D3D12_RESOURCE_BARRIER b[3]{};ID3D12Resource* x[3]{soft.Get(),keep[i].Get(),keep[2+i].Get()};for(int k=0;k<3;k++)b[k].Transition={x[k],0,U,R};l->ResourceBarrier(3,b);
  ID3D12DescriptorHeap* hs[]={heap.Get()};l->SetDescriptorHeaps(1,hs);l->SetComputeRootSignature(root.Get());l->SetPipelineState(ps.Get());auto g=heap->GetGPUDescriptorHandleForHeapStart();g.ptr+=UINT64(i*7)*unit;l->SetComputeRootDescriptorTable(0,g);
  struct{float m;UINT w,h,fresh;float s;UINT mw,mh,p;}k{much,w,h,UINT(anew||fresh),steady,mw,mh,0};fresh=false;l->SetComputeRoot32BitConstants(1,8,&k,0);l->Dispatch((w+7)/8,(h+7)/8,1);
  for(auto& y:b)std::swap(y.Transition.StateBefore,y.Transition.StateAfter);l->ResourceBarrier(3,b);D3D12_RESOURCE_BARRIER u{};u.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;l->ResourceBarrier(1,&u);
 }
};
}

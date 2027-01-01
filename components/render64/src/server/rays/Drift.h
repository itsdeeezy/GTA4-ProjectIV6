#pragma once
// Falling leaves, petals, fireflies: the two passes of Drift.hlsl. Project IV6, our own code.
#include "Common.h"
#include "WeatherPage.h"
#include "DriftDXIL.h"
#include "FallenDXIL.h"
#include <array>
namespace iv6rt {
using Tree=std::array<float,8>;      // where its foot is, how tall, colour (free), how many leaves it lets fall
class Drift {
 static constexpr UINT MOST=56,SLOTS=192;ComPtr<ID3D12RootSignature> root;ComPtr<ID3D12PipelineState> fall,lay;ComPtr<ID3D12DescriptorHeap> heap;ComPtr<ID3D12Resource> mark,up[FLIGHT];unsigned char* at[FLIGHT]{};UINT step=0,w=0,h=0;double clock=0;
public:
 bool good=false;
 bool init(ID3D12Device* d,UINT w_,UINT h_){
  w=w_;h=h_;D3D12_DESCRIPTOR_RANGE r[2]{};r[0]={D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,2,0,0};r[1]={D3D12_DESCRIPTOR_RANGE_TYPE_UAV,2,0,0,1};D3D12_ROOT_PARAMETER p[6]{};
  p[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;p[1].ParameterType=p[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;p[2].Descriptor.ShaderRegister=1;p[3].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;p[3].Descriptor.ShaderRegister=2;
  p[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;p[4].Constants={1,0,8};p[5].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;p[5].DescriptorTable={2,r};
  D3D12_ROOT_SIGNATURE_DESC rd{6,p};ComPtr<ID3DBlob> b,e;if(FAILED(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&b,&e))||FAILED(d->CreateRootSignature(0,b->GetBufferPointer(),b->GetBufferSize(),IID_PPV_ARGS(&root))))return false;
  D3D12_COMPUTE_PIPELINE_STATE_DESC c{};c.pRootSignature=root.Get();c.CS={DriftDXIL,sizeof DriftDXIL};if(FAILED(d->CreateComputePipelineState(&c,IID_PPV_ARGS(&fall))))return false;c.CS={FallenDXIL,sizeof FallenDXIL};if(FAILED(d->CreateComputePipelineState(&c,IID_PPV_ARGS(&lay))))return false;
  if(!texture(d,w,h,DXGI_FORMAT_R32_UINT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,mark))return false;      // new memory is zero
  for(UINT i=0;i<FLIGHT;i++)if(!buffer(d,MOST*32,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,false,up[i])||FAILED(up[i]->Map(0,nullptr,(void**)&at[i])))return false;
  D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,3*FLIGHT,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};if(FAILED(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap))))return false;step=d->GetDescriptorHandleIncrementSize(hd.Type);return good=true;}
 // picture: as an unordered access view, distance: for reading. Gives back how many trees it took.
 UINT record(ID3D12Device* d,ID3D12GraphicsCommandList* cmd,UINT s,float dt,const WeatherPage& p,std::vector<Tree>& trees,const float* eye,D3D12_GPU_VIRTUAL_ADDRESS frame,D3D12_GPU_VIRTUAL_ADDRESS tlas,D3D12_GPU_VIRTUAL_ADDRESS meter,ID3D12Resource* distance,ID3D12Resource* picture){
  clock=std::fmod(clock+std::min(.1f,std::max(0.f,dt)),36000.);if(!good||trees.empty()||p.season<.5f||p.winter>.5f||p.drift<.5f)return 0;const float m=p.month;if(!(m>3.2f&&m<4.75f||m>5&&m<7.3f||m>8.9f))return 0;
  auto far_=[&](const Tree& t){const float x=t[0]-eye[0],y=t[1]-eye[1];return x*x+y*y;};if(trees.size()>MOST){std::nth_element(trees.begin(),trees.begin()+MOST,trees.end(),[&](const Tree& a,const Tree& b){return far_(a)<far_(b);});trees.resize(MOST);}
  const UINT n=(UINT)trees.size();memcpy(at[s],trees.data(),n*32);
  auto q=heap->GetCPUDescriptorHandleForHeapStart();q.ptr+=SIZE_T(s*3)*step;d->CreateShaderResourceView(distance,nullptr,q);q.ptr+=step;d->CreateUnorderedAccessView(mark.Get(),nullptr,nullptr,q);q.ptr+=step;d->CreateUnorderedAccessView(picture,nullptr,nullptr,q);
  ID3D12DescriptorHeap* hs[]={heap.Get()};cmd->SetDescriptorHeaps(1,hs);cmd->SetComputeRootSignature(root.Get());cmd->SetComputeRootConstantBufferView(0,frame);cmd->SetComputeRootShaderResourceView(1,tlas);cmd->SetComputeRootShaderResourceView(2,up[s]->GetGPUVirtualAddress());cmd->SetComputeRootUnorderedAccessView(3,meter);
  struct {UINT n;float t,m,h,wx,wy,rain,gust;} k{n,float(clock),m,p.hour,p.wind[0][0],p.wind[0][1],p.rain,p.gust};cmd->SetComputeRoot32BitConstants(4,8,&k,0);auto g=heap->GetGPUDescriptorHandleForHeapStart();g.ptr+=UINT64(s*3)*step;cmd->SetComputeRootDescriptorTable(5,g);
  cmd->SetPipelineState(fall.Get());cmd->Dispatch(n*(SLOTS/64),1,1);auto b=settle(mark.Get());cmd->ResourceBarrier(1,&b);b=settle(picture);cmd->ResourceBarrier(1,&b);cmd->SetPipelineState(lay.Get());cmd->Dispatch((w+7)/8,(h+7)/8,1);b=settle(mark.Get());cmd->ResourceBarrier(1,&b);return n;}
};
}

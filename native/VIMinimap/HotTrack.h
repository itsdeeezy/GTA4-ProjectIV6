// Depth tested emission on the machined track, using the same skinned vertices and
// camera as the opaque pass. Resolve only the pixels that are visible through the rim.
namespace HotTrack {
static volatile LONG temp[24]={};
struct Sample {
    IDirect3DVertexShader9* vs=nullptr;
    IDirect3DVertexDeclaration9* decl=nullptr;
    IDirect3DVertexBuffer9* v=nullptr;IDirect3DIndexBuffer9* i=nullptr;
    UINT nv=0,pc=0;
    float constants[256*4],log[4],heat[4];
    bool logz=false;DWORD zfunc=D3DCMP_LESSEQUAL;
    void free(){
        if(vs)vs->Release();if(decl)decl->Release();if(v)v->Release();if(i)i->Release();
        vs=nullptr;decl=nullptr;v=nullptr;i=nullptr;
    }
};
static Sample draws[48];static int count=0;
static IDirect3DSurface9 *depth=nullptr,*mask=nullptr;
static IDirect3DTexture9* texture=nullptr;
static IDirect3DPixelShader9 *emit=nullptr,*emitZ=nullptr,*blur=nullptr;
static DWORD stamp=0,completed=0;
static UINT width=0,height=0;
static bool pyramid=false;
static void drop(){while(count)draws[--count].free();if(depth)depth->Release();depth=nullptr;}
static void release(){
    drop();if(mask)mask->Release();if(texture)texture->Release();
    if(emit)emit->Release();if(emitZ)emitZ->Release();if(blur)blur->Release();
    mask=nullptr;texture=nullptr;emit=emitZ=blur=nullptr;completed=0;width=height=0;
}
static const char* heatPS=R"(
float4 level:register(c218);
float4 lg:register(c209);
float4 track(float2 uv) {
    float2 q=uv-.5;float r=length(q);
    // The pressure track runs hotter than the lips. Keep a thin cool rim
    // and an irregular, continuous band at the pad path, even at maximum heat.
    float contact=smoothstep(.278,.361,r)*(1.-smoothstep(.436,.495,r));
    float rings=.013*sin(r*337.)+.013*sin(r*159.)+.017*sin(r*77.);
    float band=sin(q.x*15.+q.y*6.)*sin(q.y*13.-q.x*2.);
    float h=saturate(level.x*(.625+.375*contact+rings+.022*band));
    float cherry=smoothstep(.43,.846,h);
    float amber=smoothstep(.694,1.,h);
    float core=smoothstep(.897,1.,h);
    return float4(.80*cherry+.12*amber, .009*cherry+.149*amber+.20*core, .002*cherry+.036*core,cherry);
}
)";
static const char* spread=R"(
sampler2D image:register(s0);float4 px:register(c218);
float4 main(float2 v:VPOS):COLOR0{
    float2 uv=(v+.5)*px.xy;
    float3 a=tex2Dlod(image,float4(uv,0,0)).rgb;
    float3 bloom=0;
    if(px.z>0){
        // Low-frequency light spreads around the mouths of the bores, behind a
        // spoke and onto the adjacent casting. The sharp image stays occluded.
        for(int j=0;j<4;j++){
            float2 step=float2(j<2?-.42:.42,(j==0||j==2)?-.42:.42)*px.xy;
            bloom+=tex2Dlod(image,float4(uv+step*8,0,3)).rgb*.057;
            bloom+=tex2Dlod(image,float4(uv+step*32,0,5)).rgb*.118;
            bloom+=tex2Dlod(image,float4(uv+step*64,0,6)).rgb*.102;
        }
    }
    return float4(a+float3(1.08,.45,.21)*bloom*(1.-.65*a.r),0);
})";
static bool shaders(IDirect3DDevice9* d){
    if(blur&&emit&&emitZ)return true;
    static bool failed=false;
    if(failed)return false;
    static HMODULE mod=LoadLibraryA("d3dcompiler_47.dll");
    auto compiler=mod?(pD3DCompile)GetProcAddress(mod,"D3DCompile"):nullptr;
    if(!compiler)return false;
    auto compile=[&](std::string code,IDirect3DPixelShader9** ps){
        if(*ps)return true;
        ID3DBlob *b=nullptr,*e=nullptr;
        HRESULT hr=compiler(code.c_str(),code.size(),"friction",nullptr,nullptr,"main","ps_3_0",0,0,&b,&e);
        if(SUCCEEDED(hr)&&b)hr=d->CreatePixelShader((const DWORD*)b->GetBufferPointer(),ps);
        if(FAILED(hr)){Log("Brake heat shader %08X: %s",hr,e?(const char*)e->GetBufferPointer():"unavailable");failed=true;}
        if(b)b->Release();if(e)e->Release();return *ps!=nullptr;
    };
    return compile(std::string(heatPS)+"float4 main(float2 uv:TEXCOORD0):COLOR0{return track(uv);}",&emit)&&
       compile(std::string(heatPS)+R"(
        struct Out {float4 c:COLOR0;float z:DEPTH;};
        Out main(float2 uv:TEXCOORD0,float4 t:TEXCOORD9){
            Out o;o.c=track(uv);o.z=((-abs(t.y)>=0)?t.z*(1./t.w):log2(t.w*lg.x)*lg.y)-.000004;return o;
        })",&emitZ)&&compile(spread,&blur);
}
static void capture(IDirect3DDevice9* d,int bank,IDirect3DVertexBuffer9* v,IDirect3DIndexBuffer9* i,UINT nv,UINT pc){
    int t=temp[bank];
    if(t<21||count>=48||g_inBig||IsRemix())return;
    IDirect3DSurface9* aux=nullptr;
    if(FAILED(d->GetRenderTarget(1,&aux))||!aux)return;
    aux->Release();
    IDirect3DSurface9* z=nullptr;
    if(FAILED(d->GetDepthStencilSurface(&z))||!z)return;
    D3DSURFACE_DESC dd={};z->GetDesc(&dd);
    if(dd.Width!=g_bbW||dd.Height!=g_bbH||dd.MultiSampleType!=D3DMULTISAMPLE_NONE){z->Release();return;}
    if(depth && (depth!=z||GetTickCount()-stamp>95))drop();
    if(!depth)depth=z;else z->Release();
    auto& s=draws[count];
    if(FAILED(d->GetVertexShader(&s.vs))||!s.vs||FAILED(d->GetVertexDeclaration(&s.decl))||!s.decl||
       FAILED(d->GetVertexShaderConstantF(0,s.constants,256))||FAILED(d->GetPixelShaderConstantF(209,s.log,1))){s.free();return;}
    s.v=v;s.i=i;v->AddRef();i->AddRef();s.nv=nv;s.pc=pc;s.logz=CgPsDepth(d);s.heat[0]=t/64.f;
    d->GetRenderState(D3DRS_ZFUNC,&s.zfunc);
    stamp=GetTickCount();count++;
}
static void resolve(IDirect3DDevice9* d){
    if(!count)return;
    IDirect3DSurface9* aux=nullptr;
    if(SUCCEEDED(d->GetRenderTarget(1,&aux))&&aux){aux->Release();return;}
    if(!shaders(d)||!OvMake(d)||GetTickCount()-stamp>160){drop();return;}
    if(!texture){
        pyramid=SUCCEEDED(d->CreateTexture(g_bbW,g_bbH,0,D3DUSAGE_RENDERTARGET|D3DUSAGE_AUTOGENMIPMAP,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&texture,nullptr))&&texture;
        if(pyramid && FAILED(texture->SetAutoGenFilterType(D3DTEXF_LINEAR))){texture->Release();texture=nullptr;pyramid=false;}
        if(!pyramid && (FAILED(d->CreateTexture(g_bbW,g_bbH,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&texture,nullptr))||!texture)){drop();return;}
        texture->GetSurfaceLevel(0,&mask);width=g_bbW;height=g_bbH;
    }
    if(!g_ovSB && FAILED(d->CreateStateBlock(D3DSBT_ALL,&g_ovSB)))g_ovSB=nullptr;
    if(!mask||!g_ovSB||width!=g_bbW||height!=g_bbH||FAILED(g_ovSB->Capture())){drop();return;}
    IDirect3DSurface9 *old=nullptr,*z=nullptr;d->GetRenderTarget(0,&old);d->GetDepthStencilSurface(&z);
    if(old&&SUCCEEDED(d->SetRenderTarget(0,mask))&&SUCCEEDED(d->SetDepthStencilSurface(depth))){
        d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);d->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);
        d->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0);
        d->SetRenderState(D3DRS_COLORWRITEENABLE,15);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
        d->SetRenderState(D3DRS_ZENABLE,TRUE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);d->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
        d->SetRenderState(D3DRS_DEPTHBIAS,0);d->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS,0);
        d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_STENCILENABLE,FALSE);d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);
        for(int j=0;j<count;j++){
            auto& s=draws[j];d->SetVertexShader(s.vs);d->SetVertexDeclaration(s.decl);
            if(SetVSCF_og)SetVSCF_og(d,0,s.constants,256);else d->SetVertexShaderConstantF(0,s.constants,256);
            d->SetPixelShader(s.logz?emitZ:emit);d->SetPixelShaderConstantF(209,s.log,1);d->SetPixelShaderConstantF(218,s.heat,1);
            d->SetStreamSource(0,s.v,0,68);d->SetIndices(s.i);
            HRESULT hr=DIP_og(d,D3DPT_TRIANGLELIST,0,0,s.nv,0,s.pc);
            static int note=0;if(note++<4)Log("Hot track %u triangles, %.2f, depth %d func %u, log %f %f, pass %08X",s.pc,s.heat[0],s.logz,s.zfunc,s.log[0],s.log[1],hr);
        }
        completed=GetTickCount();
    }
    d->SetDepthStencilSurface(z);if(z)z->Release();
    if(old){d->SetRenderTarget(0,old);old->Release();}
    g_ovSB->Apply();drop();
}
static void composite(IDirect3DDevice9* d){
    if(!completed || !texture || !blur || !g_ovSB || GetTickCount()-completed>100)return;
    completed=0;
    if(FAILED(g_ovSB->Capture()))return;
    D3DVIEWPORT9 frame={0,0,width,height,0.f,1.f};
    if(FAILED(d->SetViewport(&frame))){g_ovSB->Apply();return;}
    if(pyramid)texture->GenerateMipSubLevels();
    d->SetSamplerState(0,D3DSAMP_MIPFILTER,pyramid?D3DTEXF_LINEAR:D3DTEXF_NONE);
    d->SetSamplerState(0,D3DSAMP_MAXMIPLEVEL,0);
    d->SetTexture(0,texture);d->SetPixelShader(blur);d->SetVertexShader(g_ovVS);d->SetVertexDeclaration(g_ovDecl);
    float step[]={1.f/width,1.f/height,pyramid?1.f:0.f,0};d->SetPixelShaderConstantF(218,step,1);
    d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE);
    d->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);d->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
    d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
    d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_STENCILENABLE,FALSE);
    d->SetRenderState(D3DRS_ZENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
    d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);d->SetRenderState(D3DRS_COLORWRITEENABLE,7);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);
    d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE);d->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
    d->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);
    const float q[]={-1,-1,.5f,1,1,-1,.5f,1,-1,1,.5f,1,1,1,.5f,1};
    auto hr=d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,16);
    static int logged=0;if(logged++<3){
        D3DVIEWPORT9 vp={};d->GetViewport(&vp);
        Log("Heated discs composed %ux%u mask %ux%u mips %d %08X",vp.Width,vp.Height,width,height,pyramid,hr);
    }
    g_ovSB->Apply();
}
}
extern "C" __declspec(dllexport) void __cdecl MM_Rotor(int bank,int axle,int heat) {
    if(bank>=0&&bank<12&&axle>=0&&axle<2)InterlockedExchange(&HotTrack::temp[bank+12*axle],std::clamp(heat,0,64));
}

// Half transparent snow and ice under RTX Remix: ice on glass, powder in the air. Remix gives such a film the light of lamps but none
// of the sky's, so the sky's share is carried by the material: the glow texture is colour x cover, and the vertex colour repeats the
// vertex cover (gamma coded) because Remix does not multiply a glow by opacity. No alpha test, so no speckle and no noise.
namespace NightTint{static void on(remixapi_InstanceInfoBlendEXT& bl);}
namespace Film {
static float &T_ice=T_film[0],&T_dust=T_film[1];
static float day(){return ceilf((.05f+.95f*(1-f.night))*24)/24;}            // in steps, so a standing pane is not registered anew every frame
static DWORD tint(float tone,float cover){cover=sat(cover);const float g=tone*powf(cover,1/2.2f);return col(g,g,g,cover);}
// Snow and salt that stick to a car's paint are no film before it but a part of it: Remix mixes such a decal into the surface under it, and sun, sky and lamps
// light both as one. A film of its own hid the paint and gave next to no light back, so it was darker than the paint it lay on, and where a part of a body kit
// stands over it, its edge was a black line (Snow1221 k_on_arch). Test word filmskin=0: the old film.
static bool inPaint(){return T_filmskin>.5f;}
static DWORD skin(float tone,float cover){return inPaint()?col(tone,tone,tone,cover):tint(tone,cover);}
// Remix sees a decal only from its front: clockwise, looked at from outside.
template<class A,class N> static void turn(std::vector<UINT>& t,A at,N normal){for(size_t i=0;i+2<t.size();i+=3){const P a=at(t[i]);if((at(t[i+1])-a).cross(at(t[i+2])-a).dot(normal(t[i])+normal(t[i+1])+normal(t[i+2]))>0)std::swap(t[i+1],t[i+2]);}}
struct Made{remixapi_MaterialHandle h;const wchar_t *a,*e;uint64_t hash;float glow,rough;};static std::vector<Made> madeAll;
static remixapi_MaterialHandle make(const wchar_t* a,const wchar_t* e,uint64_t hash,float glow,float rough){
 static wchar_t name[16][MAX_PATH*2];static int used=0;if(used>14)return nullptr;const wchar_t *fa=SnowStuff::file(name[used],a),*fe=SnowStuff::file(name[used+1],e);used+=2;
 remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=rough;
 op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=1;
 remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=hash;mi.albedoTexture=fa;mi.emissiveTexture=fe;mi.normalTexture=mi.tangentTexture=L"";
 mi.emissiveIntensity=glow;mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;
 remixapi_MaterialHandle h=nullptr;const auto r=g_rx->CreateMaterial(&mi,&h);Log("winter film material %d",int(r));if(r==REMIXAPI_ERROR_CODE_SUCCESS)madeAll.push_back({h,fa,fe,hash,glow,rough});return r==REMIXAPI_ERROR_CODE_SUCCESS?h:nullptr;
}
// Test word filmrough: the same materials with another roughness (below 0: also without the mask of the picture enhancer), under the same hash.
static void retune(float want){static float had=0;if(want==had)return;had=want;for(auto& m:madeAll){g_rx->DestroyMaterial(m.h);remixapi_MaterialInfoOpaqueEXT op={};op.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO_OPAQUE_EXT;op.roughnessTexture=op.metallicTexture=op.heightTexture=L"";op.albedoConstant={1,1,1};op.opacityConstant=1;op.roughnessConstant=want?fabsf(want):m.rough;op.useDrawCallAlphaState=TRUE;op.alphaTestType=7;op.dlssControlMaskIntensity=op.dlssControlMaskToneStrength=op.dlssControlMaskStructuralStrength=want<0?0.f:1.f;remixapi_MaterialInfo mi={};mi.sType=REMIXAPI_STRUCT_TYPE_MATERIAL_INFO;mi.pNext=&op;mi.hash=m.hash;mi.albedoTexture=m.a;mi.emissiveTexture=m.e;mi.normalTexture=mi.tangentTexture=L"";mi.emissiveIntensity=m.glow;mi.emissiveColorConstant={1,1,1};mi.filterMode=1;mi.wrapModeU=mi.wrapModeV=1;const auto r=g_rx->CreateMaterial(&mi,&m.h);Log("winter film material again %d",int(r));}}
static void place(remixapi_MeshHandle h,P o,P a,P b,P z,float scale,bool still,bool particle=false,bool paint=false,bool back=true){
 if(!h||(paint&&int(T_filmtest)&8))return;const int test=paint?int(T_filmtest):0;if(test&32)still=false;remixapi_InstanceInfoBlendEXT bl={};bl.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_BLEND_EXT;bl.alphaTestCompareOp=7;bl.alphaBlendEnabled=TRUE;bl.srcColorBlendFactor=6;bl.dstColorBlendFactor=7;bl.srcAlphaBlendFactor=1;bl.dstAlphaBlendFactor=0;
 bl.textureColorOperation=bl.textureAlphaOperation=3;bl.textureColorArg1Source=bl.textureAlphaArg1Source=1;bl.textureColorArg2Source=bl.textureAlphaArg2Source=2;bl.writeMask=15;
 remixapi_InstanceInfoD3DOverridesEXT ov={};ov.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO_D3D_OVERRIDES_EXT;ov.modifierFlags=1;ov.emissiveScale=paint?0:scale;bl.pNext=&ov;if(paint)NightTint::on(bl);if(T_carred>.5f){bl.isTextureFactorBlend=TRUE;bl.tFactor=0xffff0808;ov.emissiveScale=0;}
 remixapi_InstanceInfo ob={};ob.sType=REMIXAPI_STRUCT_TYPE_INSTANCE_INFO;ob.pNext=&bl;ob.mesh=h;ob.doubleSided=back&&!(test&1);if(test&4){bl.isTextureFactorBlend=TRUE;bl.tFactor=0x00ffffff;}ob.categoryFlags=REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_ANTI_CULLING;
 // Body films share the car's rigid motion. Only airborne powder is a particle.
 if(particle)ob.categoryFlags|=REMIXAPI_INSTANCE_CATEGORY_BIT_PARTICLE;
 if(paint)ob.categoryFlags|=(test&2?0:test&64?REMIXAPI_INSTANCE_CATEGORY_BIT_DECAL_STATIC:REMIXAPI_INSTANCE_CATEGORY_BIT_DECAL_NO_OFFSET)|(test&16?0:REMIXAPI_INSTANCE_CATEGORY_BIT_IGNORE_OPACITY_MICROMAP);
 auto& t=ob.transform.matrix;const P ax[3]={a,b,z};for(int i=0;i<3;i++){t[0][i]=ax[i].x;t[1][i]=ax[i].y;t[2][i]=ax[i].z;}t[0][3]=o.x;t[1][3]=o.y;t[2][3]=o.z;
 Keep::now=still;const bool kept=Keep::put(ob,bl,&ov);Keep::now=false;if(!kept)g_rx->DrawInstance(&ob);
}
}
// Has this car stood on the same spot long enough to be handed to Remix once instead of every frame?
struct Calm{float at[12]={};UINT n=0;bool still(P o,P a,P b,P z){const float q[12]={o.x,o.y,o.z,a.x,a.y,a.z,b.x,b.y,b.z,z.x,z.y,z.z};if(memcmp(q,at,sizeof at)){memcpy(at,q,sizeof at);n=0;}else n++;return n>40;}};

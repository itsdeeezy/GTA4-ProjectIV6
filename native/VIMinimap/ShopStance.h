#pragma once
#include <math.h>
// Tilt in the plane of the steered axle and chassis up. Wheel spin acts about
// row X, so rotating about local Y would make a spinning wheel wobble.
struct ShopTilt {
    float original[9], last[9];
    bool valid;
    void apply(float *m, const float *up, const float *right, float s, float co) {
        float rows[9]; bool held=valid;
        for(int i=0;i<9;i++) {
            rows[i]=m[i+i/3];
            if(fabsf(rows[i]-last[i])>2.e-6f)held=false;
        }
        if(held)for(int i=0;i<9;i++) m[i+i/3]=rows[i]=original[i];
        valid=false;
        if(s==0.f)return;
        float x[3],u[3];float ul=0.f,proj=0.f;
        for(int j=0;j<3;j++)ul+=up[j]*up[j];
        if(!(ul>.25f && ul<4.f))return;
        ul=1.f/sqrtf(ul);
        for(int j=0;j<3;j++){u[j]=up[j]*ul;proj+=u[j]*rows[j];}
        float len=0.f,dot=0.f;
        for(int j=0;j<3;j++){x[j]=rows[j]-proj*u[j];len+=x[j]*x[j];dot+=x[j]*right[j];}
        if(!(len>1.e-8f && len<4.f))return;
        float inv=1.f/sqrtf(len);
        if(fabsf(dot)*inv<.55f)return;
        for(int j=0;j<3;j++)x[j]*=dot<0.f?-inv:inv;
        for(int row=0;row<3;row++) {
            const float *v=rows+row*3;
            float a=0.f,b=0.f;
            for(int j=0;j<3;j++){a+=v[j]*x[j]; b+=v[j]*u[j];}
            for(int j=0;j<3;j++) {
                int k=3*row+j;
                original[k]=v[j];
                last[k]=m[4*row+j]=v[j]+((co-1.f)*a-s*b)*x[j]+((co-1.f)*b+s*a)*u[j];
            }
        }
        valid=true;
    }
};
// Displace both the rotating wheel and its fixed hub in chassis space.
// When IV leaves the matrix alone, remove our previous translation before adding the new one.
struct ShopTrack {
    float source[3],result[3];
    bool set;
    void apply(float *m,const float *right,float distance) {
        bool held=set;
        for(int j=0;j<3;j++) if(fabsf(m[12+j]-result[j])>.0002f)held=false;
        if(held) for(int j=0;j<3;j++)m[12+j]=source[j];
        set=false;
        if(distance==0.f)return;
        float d=0.f;
        for(int j=0;j<3;j++)d+=right[j]*right[j];
        if(!(d>.25f && d<4.f))return;
        float gain=distance/sqrtf(d);
        for(int j=0;j<3;j++) {
            source[j]=m[12+j];
            result[j]=m[12+j]=source[j]+gain*right[j];
        }
        set=true;
    }
};

struct ShopStance {
    ShopTrack track[8];
    float width[4]; // LF, RF, LR, RR. Each hub repeats its own wheel offset.
    short axle[8];
    float sn,cs;
    bool applied;
    ShopTilt tilt[8];
    bool displaced() const {return sn!=0.f || width[0]!=0.f || width[1]!=0.f || width[2]!=0.f || width[3]!=0.f;}
    bool active() const {return displaced() || applied;}
    float distance(int k) const {return ((k&1)?1.f:-1.f)*width[k&3];}
    void resetWidth() {width[0]=width[1]=width[2]=width[3]=0.f;}
};

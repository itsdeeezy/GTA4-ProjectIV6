#pragma once
// The camera of this frame, the same in every frame it stands still. Taken out of the first thing the game draws it carried that thing's rounding: its
// place in the city, 1000 to 2000 m, times the matrix, in 32 bits. That thing is another one from frame to frame, and through the near plane of 0.1 m it
// became 4 mm of distance at 8 m (at worst 2 cm) and five times that at 40 m: snow lying close on a thing won and lost against it along its rim. So the
// directions and the place come from the game's own camera (c12..c15), and the lens from an average that only starts anew when it really changes.
// If the two ever show another picture (a camera of another frame would make all snow swim against the city at speed), the first draw's is taken as it was.
namespace Steady{
static double shift=0,place_=0,turn_=0;static int apart=0;      // since the last line in the log: greatest difference in pixels, metres and radians, frames that kept the old one
static struct Held{double v=0;int n=0;double take(double x,double tol,int most=64){if(n&&fabs(x-v)<tol){n=std::min(n+1,most);v+=(x-v)/n;}else{v=x;n=1;}return v;}} lens_[3][3],zA,zB;
static bool good=false;static int kept=0,raw=0;static double worst=0;
static void note(const char* what,double v){apart++;static int said=0;if(said<60){said++;Log("steady camera: frame %d as the first draw gave it, %s differs by %.5f, eye %.3f %.3f %.3f",int(g_presents),what,v,g_vsc[15][0],g_vsc[15][1],g_vsc[15][2]);}}
static bool make(float* m){
 const float (*Q)[4]=&g_vsc[12];const float* E=g_vsc[15];static const int K[3]={0,1,3};
 for(int i=0;i<3;i++)for(int j=i;j<3;j++)if(!(fabsf(Q[i][0]*Q[j][0]+Q[i][1]*Q[j][1]+Q[i][2]*Q[j][2]-(i==j))<1e-4f)){raw++;return false;}
 double c[3][3],a[3][3];
 for(int i=0;i<3;i++){const float* g=m+K[i];const double len=sqrt(double(g[0])*g[0]+double(g[4])*g[4]+double(g[8])*g[8]),miss=fabs(g[12]+double(g[0])*E[0]+double(g[4])*E[1]+double(g[8])*E[2])/len;place_=std::max(place_,miss);if(!(miss<.004)){note("place",miss);raw++;return false;}
  for(int j=0;j<3;j++)a[i][j]=double(g[0])*Q[j][0]+double(g[4])*Q[j][1]+double(g[8])*Q[j][2];}
 float was[16];memcpy(was,m,64);
 double A=double(m[2])*m[3]+double(m[6])*m[7]+double(m[10])*m[11];const double B=double(g_vsc[11][2])-A*double(g_vsc[11][3]);
 for(auto& r:c)for(auto& v:r)v=0;
 for(int i=0;i<3;i++)for(int j=0;j<3;j++){const double v=lens_[i][j].take(a[i][j],3e-6);for(int k=0;k<3;k++)c[i][k]+=v*Q[j][k];}
 A=zA.take(A,2e-6);const double b=zB.take(B,4e-4,512);if(zB.n>8)worst=std::max(worst,fabs(double(m[14])-A*double(m[15])-b)/std::max(fabs(b),1e-6));
 double w[4];for(int i=0;i<3;i++){double t=0;for(int k=0;k<3;k++){m[k*4+K[i]]=float(c[i][k]);t-=c[i][k]*E[k];}m[12+K[i]]=float(t);if(i==2){for(int k=0;k<3;k++)w[k]=c[i][k];w[3]=t;}}
 for(int k=0;k<4;k++)m[k*4+2]=float(A*w[k]+(k==3?b:0));

 double px=0;for(double D:{4.,60.})for(double s:{-.5,.5}){double q[2][4];for(int k=0;k<4;k++)for(int o=0;o<2;o++){const float* M=o?m:was;q[o][k]=M[12+k];for(int j=0;j<3;j++)q[o][k]+=M[j*4+k]*(E[j]+D*(w[j]+s*c[0][j]));}
  for(int k=0;k<2;k++)px=std::max(px,fabs(q[0][k]/q[0][3]-q[1][k]/q[1][3])*g_bbW*.5);}
 for(int i=0;i<3;i++)for(int j=0;j<3;j++)if(fabs(a[i][j])<.2)turn_=std::max(turn_,fabs(a[i][j]));
 px/=std::max(1.,fabs(lens_[0][0].v)+fabs(lens_[0][1].v)+fabs(lens_[0][2].v));shift=std::max(shift,px);if(!(px<.35))      /* a long lens enlarges the rounding with everything else */{memcpy(m,was,64);note("picture, pixels",px);raw++;return false;}
 kept++;good=true;return true;
}
// Even an exact camera is rounded again as a matrix over the whole city. A shader that takes its depth out of the distance (o.p.w), z = x*w + y, has none of that.
static const float* depth(){static float k[4];if(good){k[0]=float(zA.v);k[1]=float(zB.v);}else{const float A=vp[2]*vp[3]+vp[6]*vp[7]+vp[10]*vp[11];k[0]=A;k[1]=vp[14]-A*vp[15];}return k;}
static void tell(){static DWORD at=0;const DWORD now=GetTickCount();if(now-at<10000)return;at=now;Log("steady camera: %d frames, %d as the first draw gave it, near %.4f, depth of the old way off by at worst %.2f %% of the distance; greatest difference to the first draw %.3f pixels, %.5f m, %.6f radians",kept,raw,fabs(zB.v),100*worst,shift,place_,turn_);kept=raw=apart=0;worst=shift=place_=turn_=0;}
}

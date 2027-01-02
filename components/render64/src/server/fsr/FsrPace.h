#pragma once
#include <windows.h>
#include <algorithm>
namespace IV6Amd {
// Without V-Sync two presents in a row replace each other at once and the
// generated picture is never seen. Hold the real one back until half of the
// usual frame time has passed. The time spent waiting is taken out of the
// measured frame time, so a slow frame can never make the next wait longer.
struct Pace {
 LARGE_INTEGER freq{},last{},shown{};
 HANDLE timer=nullptr;
 double usual=0,spent=0,total=0;   // milliseconds
 unsigned waits=0;
 Pace(){
  QueryPerformanceFrequency(&freq);
  timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
 }
 ~Pace(){if(timer)CloseHandle(timer);}
 Pace(const Pace&)=delete;
 Pace& operator=(const Pace&)=delete;
 double ms(const LARGE_INTEGER& a,const LARGE_INTEGER& b)const{return double(b.QuadPart-a.QuadPart)*1000./double(freq.QuadPart);}
 // At the start of each Present of the game.
 void frame(){
  LARGE_INTEGER t;QueryPerformanceCounter(&t);
  if(last.QuadPart){
   const double own=ms(last,t)-spent;
   if(own>0&&own<100)usual=usual>0?usual+(own-usual)*.1:own;
  }
  last=shown=t;spent=0;
 }
 // k-th of n steps of the usual frame time.
 double target(unsigned k=1,unsigned n=2)const{return (std::min)(usual*k/n,double(16*k));}
 void wait(unsigned k=1,unsigned n=2){
  const double goal=target(k,n);
  LARGE_INTEGER begin,t;QueryPerformanceCounter(&begin);t=begin;
  const double left=goal-ms(shown,t);
  if(left<=.05)return;
  if(timer&&left>1.2){
   LARGE_INTEGER due;due.QuadPart=-LONGLONG((left-.8)*10000.);
   if(SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE))WaitForSingleObject(timer,40);
  }
  do{YieldProcessor();QueryPerformanceCounter(&t);}while(ms(shown,t)<goal);
  const double now=ms(begin,t);spent+=now;total+=now;++waits;
 }
 double average()const{return waits?total/waits:0;}
};
}

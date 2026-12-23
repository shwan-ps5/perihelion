// how hard is a sky to FIND: throws aimed roughly at each star in turn as a new player does, any strength. % that light everything, and % that light all but one. find FIRST END
#include <cstdio>
#include <cstdlib>
#include <random>
#include <algorithm>
#include "../core/orbit.h"
using namespace orbit;
int main(int c,char**v){ int a=atoi(v[1]),b=atoi(v[2]); for(int i=a;i<b;i++){ const Level&l=levels()[i]; auto bodies=l.bodies; for(auto&x:bodies) if(x.movable) x.pos=x.sol;
 std::mt19937 r(7); std::normal_distribution<float> n; std::uniform_real_distribution<float> u(0.4f,2.2f); int near=0; for(size_t s=1;s<l.stars.size();s++) if(len(l.stars[s]-l.cradle)<len(l.stars[near]-l.cradle)) near=s;
 const int N=12000; int ok=0,al=0; for(int k=0;k<N;k++){ V3 d=unit(l.stars[near]-l.cradle)+V3{n(r),n(r),n(r)}*0.22f; Flight f; f.p=l.cradle; f.v=unit(d)*u(r); if(fly(l,bodies,f)) ok++; else if(__builtin_popcount(f.lit)==(int)l.stars.size()-1) al++; }
 float dev=std::acos(std::clamp(dot(unit(l.throwV),unit(l.stars[near]-l.cradle)),-1.f,1.f))*57.3f;
 printf("%2d %-16s stars %zu | lights all %.2f%%  all but one %.1f%% | aim off the first star by %.0f deg, speed %.1f\n",i,l.name,l.stars.size(),100.f*ok/N,100.f*al/N,dev,len(l.throwV)); } }

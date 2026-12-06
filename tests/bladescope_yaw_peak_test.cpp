#include "bladescope_yaw_analysis.h"
#include <cassert>
#include <iostream>
using namespace BladeFit;
using namespace BladeYawPeak;
using Samples=std::vector<BladeYaw::Sample>;
int main(){
  Params p;p.rated=6000;p.cutIn=3;p.ratedWind=12;p.cutOut=25;Config c;
  Samples data;size_t id=0;double t=86400;
  for(int a=-20;a<=20;a+=2)for(int n=0;n<6;++n){data.push_back({t,7.15,a+.1,3000-2*std::pow(a+.1-2,2),missing(),missing(),missing(),1,0,{Wind,id++}});t+=10;}
  const auto result=analyze(data,p,c,7,8,1,-20,21,2);
  assert(result.used==data.size()&&result.cadence==10&&result.bands.size()==1&&result.timeBuckets==data.size());
  assert(result.bands[0].valid&&std::abs(result.bands[0].peak-2)<1e-8); // One day, 10s cadence: no stable-block/date gate.
  Samples sparse{data.front()};auto one=analyze(sparse,p,c,7,8,1,-20,21,2);
  assert(one.bands.size()==1&&one.bands[0].bins.size()==1&&!one.bands[0].valid);
  auto flat=data;for(auto& s:flat)s.power=3000;
  auto platform=analyze(flat,p,c,7,8,1,-20,21,2);assert(!platform.bands[0].valid&&!platform.bands[0].bins.empty());
  auto rated=data;for(auto& s:rated){s.wind=13;s.power=6000;}
  auto high=analyze(rated,p,c,13,14,1,-20,21,2);assert(!high.bands[0].valid&&!high.bands[0].bins.empty());
  auto half=data;half.erase(std::remove_if(half.begin(),half.end(),[](const auto& s){return s.angle<4;}),half.end());
  assert(!analyze(half,p,c,7,8,1,-20,21,2).bands[0].valid);
  // Different sampling densities in separate occupied seconds receive equal temporal weight.
  Samples uneven;for(int n=0;n<100;++n)uneven.push_back({n*.01,7.15,0,3000,missing(),missing(),missing(),1,0,{Wind,size_t(n)}});
  uneven.push_back({1,7.15,0,4000,missing(),missing(),missing(),1,0,{Wind,100}});
  uneven.push_back({2,7.15,0,5000,missing(),missing(),missing(),1,0,{Wind,101}});
  auto balanced=analyze(uneven,p,c,7,8,1,-20,21,2);assert(balanced.timeBuckets==3&&std::abs(balanced.bands[0].bins[0].power-4000)<1e-8);
  auto gap=data;for(size_t i=30;i<gap.size();++i)gap[i].time+=86400;
  auto g=analyze(gap,p,c,7,8,1,-20,21,2);assert(g.gaps==1&&g.timeBuckets==data.size());
  auto bound=p;bound.cutIn=8;assert(analyze(data,bound,c,7,8,1,-20,21,2).bands.empty());
  auto dup=data;dup.insert(dup.begin()+1,dup.front());assert(analyze(dup,p,c,7,8,1,-20,21,2).duplicateTimes==1);
  // Reversed wind distributions produce raw differences but no matched angle effect.
  Samples mixture;
  for(int pass=0;pass<2;++pass)for(int a=-10;a<=10;a+=2)for(int w=0;w<2;++w)
    for(int n=0;n<((a==4)==(w==1)?18:4);++n){
      auto record=data.front();record.time=mixture.size()*10.+pass*10000;record.id.second=mixture.size();
      record.angle=a+.1;record.wind=7.15+.5*w;record.power=2500+900*w;
      mixture.push_back(record);
    }
  auto mix=analyze(mixture,p,c,7,8,1,-20,21,2).bands.at(0);
  assert(!mix.valid&&std::abs(mix.bins[0].power-mix.bins[7].power)>400);
  for(const auto& bin:mix.bins)assert(std::abs(bin.relative)<1e-8);
  for(auto& record:mixture)record.power-=3*std::pow(record.angle-4,2);
  auto verified=analyze(mixture,p,c,7,8,1,-20,21,2).bands.at(0);
  assert(verified.valid&&verified.repeated&&std::abs(verified.peak-4)<1e-8);
  assert(std::isfinite(verified.shiftedPeak)&&verified.segments==2);
  auto singlePeriod=mixture;for(size_t i=0;i<singlePeriod.size();++i)singlePeriod[i].time=10*i;
  auto provisional=analyze(singlePeriod,p,c,7,8,1,-20,21,2).bands.at(0);
  assert(provisional.valid&&!provisional.repeated&&provisional.segments==1);
  assert(platform.bands[0].reason.find("平台")!=std::string::npos);
  auto nobase=analyze(mixture,p,c,7,8,1,-20,21,2,nullptr,30,32).bands.at(0);
  assert(!nobase.valid&&!std::isfinite(nobase.bins.front().relative));
  std::atomic_bool stop{true};bool cancelled=false;try{analyze(data,p,c,7,8,1,-20,21,2,&stop);}catch(...){cancelled=true;}assert(cancelled);
  std::cout<<"M56 simple bins: 10s/one-day plotting, sparse/flat/rated/one-sided display, equal time buckets, gaps, bounds and cancellation passed\n";
}

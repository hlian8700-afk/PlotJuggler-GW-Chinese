#include "bladescope_yaw_analysis.h"
#include <cassert>
#include <iostream>
using namespace BladeFit;
using namespace BladeYawPeak;
int main(){
  Params p;p.rated=6000;p.cutIn=3;p.ratedWind=12;p.cutOut=25;
  Config c;c.machineConfirmed=true;c.minDuration=100;c.bootstrap=20;
  std::vector<Block> blocks;
  for(int day=1;day<=4;++day)for(int a=-20;a<=20;a+=2)for(int j=0;j<12;++j)
    blocks.push_back({double(day*86400+j*60),7.15,double(a)+.1,3000-2*std::pow(a+.1-2,2),59,day});
  auto band=curve(blocks,7,8,0,-20,21,2,c);assert(band.valid&&std::abs(band.peak-2)<1e-8);
  auto coarse=curve(blocks,7,8,0,-20,21,4,c);assert(coarse.valid&&std::abs(coarse.peak-2)<1);
  auto dates=blocks;for(auto& b:dates)b.day=1+(int(std::round(b.angle))%4+4)%4;
  assert(!curve(dates,7,8,0,-20,21,2,c).valid); // No common date support: never pool a temporal trend into yaw bias.
  auto flat=blocks;for(auto& b:flat)b.power=3000;
  assert(!curve(flat,7,8,0,-20,21,2,c).valid);
  auto one=blocks;one.erase(std::remove_if(one.begin(),one.end(),[](Block b){return b.angle<4;}),one.end());
  assert(!curve(one,7,8,0,-20,21,2,c).valid);
  auto mismatch=blocks;for(auto& b:mismatch)b.wind=b.angle<0?7.05:7.95;
  assert(!curve(mismatch,7,8,0,-20,21,2,c).valid);
  // Actual sample/block pipeline, four independent days; missing anchor indices break continuity.
  std::vector<BladeYaw::Sample> samples;size_t id=0;
  for(const auto& b:blocks)for(int t=0;t<60;++t)samples.push_back({b.time+t,b.wind,b.angle,b.power,missing(),missing(),missing(),b.day,0,{Wind,id++}});
  // Sort by time for realistic source order (angle sweeps in independent intervals).
  samples.clear();id=0;
  for(int d=1;d<=4;++d){double t=d*86400;for(int a=-20;a<=20;a+=2)for(int j=0;j<12;++j)
    for(int n=0;n<60;++n)samples.push_back({t++,7.15,a+.1,3000-2*std::pow(a+.1-2,2),missing(),missing(),missing(),d,0,{Wind,id++}});}
  auto result=analyze(samples,p,c,7,8,1,-20,21,2);assert(result.stableBlocks&&result.bands[0].valid);
  assert(std::abs(result.bands[0].peak-2)<1e-8&&std::isfinite(result.bands[0].ciLow));
  auto single=samples;single.erase(std::remove_if(single.begin(),single.end(),[](const auto& s){return s.day!=1;}),single.end());
  assert(!analyze(single,p,c,7,8,1,-20,21,2).bands[0].valid);
  auto plateau=samples;for(auto& s:plateau){s.wind=13;s.power=6000;}
  auto plateauResult=analyze(plateau,p,c,13,14,1,-20,21,2);
  assert(plateauResult.displayOnlyBlocks&& !plateauResult.bands[0].valid && !plateauResult.bands[0].bins.empty());
  auto off=c;off.machineConfirmed=false;assert(analyze(samples,p,off,7,8,1,-20,21,2).bands.empty());
  auto p2=p;p2.cutIn=8;assert(analyze(samples,p2,c,7,8,1,-20,21,2).bands.empty());
  auto sparse=samples;for(size_t i=0;i<sparse.size();++i)sparse[i].id.second=2*i;
  assert(analyze(sparse,p,c,7,8,1,-20,21,2).stableBlocks==0);
  std::vector<BladeYaw::Sample> irregular;size_t ii=0;
  for(int k=0;k<12;++k){for(int n=0;n<300;++n)irregular.push_back({k*60+n*.1,7.15,0,3000,missing(),missing(),missing(),1,0,{Wind,ii++}});
    for(int n=30;n<60;++n)irregular.push_back({double(k*60+n),7.15,0,4000,missing(),missing(),missing(),1,0,{Wind,ii++}});}
  auto wc=c;wc.maxPowerSD=1;auto weighted=analyze(irregular,p,wc,7,8,1,-20,21,2);
  assert(std::abs(weighted.bands[0].bins[0].power-(30.*3000+29.*4000)/59)<1e-6);
  for(auto& s:samples)s.peakSettled=false;
  assert(analyze(samples,p,c,7,8,1,-20,21,2).stableBlocks==0);
  std::atomic_bool stop{true};bool canceled=false;try{curve(blocks,7,8,0,-20,21,2,c,&stop);}catch(...){canceled=true;}assert(canceled);
  std::cout<<"M56 peak: known shift, flat/one-sided/common-support rejection, block coverage, dates, machine bounds and cancellation passed\n";
}

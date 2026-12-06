#pragma once
#include "bladescope_fit_math.h"
#include <tuple>

// Display all valid bins first. Local peaks are descriptive references, not calibration.
namespace BladeYawPeak {
using namespace BladeFit;
struct Config { double settleSeconds=60; }; // Legacy settling remains available to other M56 views.
struct AngleBin {
  int index=0;double angle=0,power=0,wind=0,sd=0;
  size_t samples=0,blocks=0; // Original records and occupied equal-time buckets.
};
struct Band {
  int index=0;double low=0,high=0,peak=missing(),peakPower=missing(),windMismatch=missing();
  size_t samples=0,blocks=0,groups=0;bool valid=false;std::string reason;
  std::vector<AngleBin> bins;Points fitted;
};
struct Result {
  std::vector<Band> bands;size_t input=0,used=0,timeBuckets=0,outside=0,duplicateTimes=0,gaps=0;
  double low=missing(),high=missing(),cadence=missing(),quantum=1;std::string outcome;
};
inline void check(const std::atomic_bool* stop){if(stop&&stop->load())throw std::runtime_error("计算已取消");}
inline void validate(const Config& c){if(!std::isfinite(c.settleSeconds)||c.settleSeconds<0)throw std::runtime_error("偏航稳定时间无效");}
inline int idx(double x,double lo,double hi,double step) {
  if(!std::isfinite(x)||x<lo||x>hi)return -1;
  return std::min(int(std::ceil((hi-lo)/step))-1,int(std::floor((x-lo)/step+1e-10)));
}
inline void fit(Band& band,const Params& p,double step) {
  band.reason="仅展示分箱趋势：角度覆盖或有效样本不足";
  std::vector<const AngleBin*> eligible;
  for(const auto& bin:band.bins)if(bin.blocks>=3)eligible.push_back(&bin);
  if(eligible.size()<5)return;
  const auto top=std::max_element(eligible.begin(),eligible.end(),[](const auto* a,const auto* b){return a->power<b->power;});
  const auto center=size_t(top-eligible.begin());
  if(center<2||center+2>=eligible.size()){band.reason="仅展示分箱趋势：最高功率位于观测边界";return;}
  Points local;double minWind=std::numeric_limits<double>::infinity(),maxWind=-minWind;
  for(size_t i=center-2;i<=center+2;++i){
    if(i>center-2&&eligible[i]->index!=eligible[i-1]->index+1){band.reason="仅展示分箱趋势：峰值附近存在缺箱";return;}
    const auto& b=*eligible[i];local.push_back({b.angle,b.power});minWind=std::min(minWind,b.wind);maxWind=std::max(maxWind,b.wind);
  }
  band.windMismatch=maxWind-minWind;
  if(band.windMismatch>.2){band.reason="仅展示分箱趋势：角度组平均风速差超过0.2 m/s";return;}
  const double topPower=(*top)->power;
  if((p.ratedWind>0&&maxWind>=p.ratedWind)||(p.rated>0&&topPower>=.95*p.rated)){
    band.reason="功率平台／接近额定区，仅展示分箱趋势";return;}
  if(topPower<=0||(p.rated>0&&topPower<.05*p.rated)){band.reason="低功率区，仅展示分箱趋势";return;}
  Polynomial model;try{model=regress(local,2);}catch(...){return;}
  const double a=model.coefficients[2],b=model.coefficients[1];
  if(!(a<0)){band.reason="未形成向下峰值，仅展示分箱趋势";return;}
  const double peak=model.origin-model.scale*b/(2*a),power=model(peak);
  if(!std::isfinite(peak)||!std::isfinite(power)||power<=0||peak<=local[1].x||peak>=local[3].x){band.reason="峰值缺少两侧支持，仅展示分箱趋势";return;}
  const double gain=power-std::max(model(local.front().x),model(local.back().x));
  if(gain/power<.001){band.reason="功率曲线过平，仅展示分箱趋势";return;}
  for(size_t i=1;i+1<eligible.size();++i)
    if(std::abs(int(i)-int(center))>2&&eligible[i]->power>=eligible[i-1]->power&&eligible[i]->power>=eligible[i+1]->power&&eligible[i]->power>=topPower-std::max(1.,.002*topPower)){
      band.reason="存在多个相近峰值，仅展示分箱趋势";return;}
  band.valid=true;band.peak=peak;band.peakPower=power;
  band.fitted=sample(local.front().x,local.back().x,[&](double x){return model(x);});
  band.reason="局部拟合参考；不是校准角或控制补偿量";
}
template<class Samples> Result analyze(const Samples& samples,const Params& p,const Config&,
    double windLow,double windHigh,double windStep,double angleLow,double angleHigh,double angleStep,
    const std::atomic_bool* stop=nullptr) {
  Result r;r.input=samples.size();check(stop);
  r.low=windLow;r.high=windHigh;
  const bool machineBounds=std::isfinite(p.cutIn)&&std::isfinite(p.cutOut)&&p.cutIn>=0&&p.cutOut>p.cutIn;
  if(machineBounds){r.low=std::max(r.low,p.cutIn);r.high=std::min(r.high,p.cutOut);}
  if(r.low>=r.high){r.outcome="分析风速与当前机组切入／切出范围无交集";return r;}
  // Infer cadence from adjacent original anchor records, not gaps created by filters.
  std::vector<double> intervals;intervals.reserve(std::min<size_t>(samples.size(),100000));
  for(size_t i=1;i<samples.size();++i){if(i%4096==0)check(stop);
    const double dt=samples[i].time-samples[i-1].time;
    if(samples[i].id.second==samples[i-1].id.second+1&&dt>0&&std::isfinite(dt)&&intervals.size()<100000)intervals.push_back(dt);}
  if(!intervals.empty()){auto mid=intervals.begin()+intervals.size()/2;std::nth_element(intervals.begin(),mid,intervals.end());r.cadence=*mid;r.quantum=std::max(1.,r.cadence);}
  struct Acc { Bin wind,power;double sn=0,cs=0;size_t records=0;std::set<long long> days; };
  std::map<std::pair<int,int>,Acc> bins;
  Acc bucket;long long key=0;bool occupied=false;double previous=missing();
  auto flush=[&]{if(!bucket.records)return;
    const double angle=std::atan2(bucket.sn,bucket.cs)*180/pi;
    const int w=idx(bucket.wind.y,windLow,windHigh,windStep),a=idx(angle,angleLow,angleHigh,angleStep);
    if(w>=0&&a>=0){auto& target=bins[{w,a}];target.wind.add(0,bucket.wind.y);target.power.add(angle,bucket.power.y);
      target.records+=bucket.records;target.days.insert(bucket.days.begin(),bucket.days.end());++r.timeBuckets;}
    bucket=Acc{};};
  for(size_t i=0;i<samples.size();++i){if(i%4096==0)check(stop);const auto& s=samples[i];
    if(!std::isfinite(s.time)||!std::isfinite(s.wind)||!std::isfinite(s.power)||!std::isfinite(s.angle)||s.wind<r.low||s.wind>r.high){++r.outside;continue;}
    if(std::isfinite(previous)&&s.time<=previous){++r.duplicateTimes;continue;}
    if(std::isfinite(previous)&&std::isfinite(r.cadence)&&s.time-previous>3*r.cadence)++r.gaps;
    previous=s.time;const auto next=static_cast<long long>(std::floor(s.time/r.quantum+1e-7));
    if(occupied&&next!=key)flush();occupied=true;key=next;
    bucket.wind.add(0,s.wind);bucket.power.add(0,s.power);bucket.sn+=std::sin(s.angle*pi/180);bucket.cs+=std::cos(s.angle*pi/180);
    ++bucket.records;bucket.days.insert(s.day);++r.used;
  }flush();
  std::map<int,Band> bands;std::map<int,std::set<long long>> dates;
  for(const auto& entry:bins){const int w=entry.first.first,a=entry.first.second;const auto& value=entry.second;
    auto& band=bands[w];band.index=w;band.low=std::max(r.low,windLow+w*windStep);band.high=std::min(r.high,windLow+(w+1)*windStep);
    band.samples+=value.records;band.blocks+=value.power.n;dates[w].insert(value.days.begin(),value.days.end());
    band.bins.push_back({a,value.power.x,value.power.y,value.wind.y,value.power.sd(),value.records,value.power.n});
  }
  size_t peaks=0;
  for(auto& entry:bands){check(stop);auto& band=entry.second;band.groups=dates[entry.first].size();fit(band,p,angleStep);peaks+=band.valid;r.bands.push_back(std::move(band));}
  r.outcome=r.bands.empty()?"筛选后无可绘制数据，请检查测点、时间与风速范围":peaks?"已显示分箱曲线及局部峰值参考":"已显示分箱趋势；当前数据暂不提供峰值参考";
  return r;
}
}

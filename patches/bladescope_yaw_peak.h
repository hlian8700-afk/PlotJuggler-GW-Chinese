#pragma once
#include "bladescope_fit_math.h"
#include <random>
#include <tuple>

// Descriptive performance screening. No controller compensation is generated.
namespace BladeYawPeak {
using namespace BladeFit;
struct Config {
  bool machineConfirmed=false;
  double blockSeconds=60,maxGapSeconds=5,minBlockCoverage=.8;
  double maxWindSD=.5,maxAngleSD=3,maxPowerSD=.05,settleSeconds=60;
  double minPowerFraction=.05,maxPowerFraction=.90,matchWindStep=.1;
  double maxWindMismatch=.10,minMatchedCoverage=.5,minPeakGain=.002;
  double minDuration=600,maxSensitivity=2,maxIntervalWidth=6;
  int minBlocks=5,minAngleBins=5,minGroups=3,bootstrap=100;
};
struct Block {
  double time=0,wind=0,angle=0,power=0,duration=0;long long day=0;bool estimate=true;
};
struct AngleBin {
  int index=0;double angle=0,power=0,wind=0,sd=0,duration=0,coverage=0;
  size_t blocks=0;bool matched=false;size_t matchedBlocks=0;double matchedDuration=0;
};
struct Band {
  int index=0;double low=0,high=0,peak=missing(),peakPower=missing(),ciLow=missing(),ciHigh=missing();
  double duration=0,coverage=0,windMismatch=missing(),sensitivity=missing();
  size_t blocks=0,groups=0;bool valid=false;std::string reason;
  std::vector<AngleBin> bins;Points fitted;Polynomial model{};
};
struct Result {
  std::vector<Band> bands;size_t input=0,stableBlocks=0,shortBlocks=0,unstableBlocks=0,outside=0,displayOnlyBlocks=0;
  double low=missing(),high=missing();std::string outcome;
};
inline void check(const std::atomic_bool* stop){if(stop&&stop->load())throw std::runtime_error("计算已取消");}
inline void validate(const Config& c) {
  for(double x:{c.blockSeconds,c.maxGapSeconds,c.minBlockCoverage,c.maxWindSD,c.maxAngleSD,c.maxPowerSD,
      c.settleSeconds,c.minPowerFraction,c.maxPowerFraction,c.matchWindStep,c.maxWindMismatch,
      c.minMatchedCoverage,c.minPeakGain,c.minDuration,c.maxSensitivity,c.maxIntervalWidth})
    if(!std::isfinite(x)||x<0)throw std::runtime_error("峰值分析参数须为有限非负数");
  if(c.blockSeconds<=0||c.maxGapSeconds<=0||c.matchWindStep<=0||c.minBlockCoverage<=0||c.minBlockCoverage>1||
      c.minMatchedCoverage>1||c.minPowerFraction>=c.maxPowerFraction||c.maxPowerFraction>1||
      c.minBlocks<2||c.minAngleBins<5||c.minGroups<3||c.bootstrap<20||c.bootstrap>500)
    throw std::runtime_error("请检查峰值分析的时间块、覆盖率、功率比例和最低有效量");
}
inline int idx(double x,double lo,double hi,double step) {
  if(x<lo||x>hi)return -1;
  return std::min(int(std::ceil((hi-lo)/step))-1,int(std::floor((x-lo)/step)));
}
// Common fine-wind support, equal target distribution in every retained angle group.
inline Band curve(const std::vector<Block>& data,double lo,double hi,int bandIndex,
                  double angleLow,double angleHigh,double angleStep,const Config& c,
                  const std::atomic_bool* stop=nullptr) {
  Band out;out.low=lo;out.high=hi;out.index=bandIndex;out.blocks=data.size();
  std::set<long long> days;using MatchKey=std::pair<long long,int>;std::map<int,std::map<MatchKey,std::vector<const Block*>>> cells;
  for(const auto& b:data){check(stop);int a=idx(b.angle,angleLow,angleHigh,angleStep);if(a<0)continue;
    cells[a][{b.day,int(std::floor((b.wind-lo)/c.matchWindStep))}].push_back(&b);days.insert(b.day);out.duration+=b.duration;}
  out.groups=days.size();std::vector<int> eligible;
  for(const auto& a:cells){size_t n=0;double duration=0;Bin power,wind,angle;
    for(const auto& w:a.second)for(auto* b:w.second){++n;duration+=b->duration;power.add(0,b->power);wind.add(0,b->wind);angle.add(0,b->angle);}
    out.bins.push_back({a.first,angle.y,power.y,wind.y,power.sd(),duration,0,n,false});
    if(n>=size_t(c.minBlocks)&&duration>=c.minDuration)eligible.push_back(a.first);
  }
  if(eligible.size()<size_t(c.minAngleBins)){out.reason="稳定时间块或角度覆盖不足；可查看分箱或正负配对";return out;}
  std::map<MatchKey,size_t> common;
  for(const auto& w:cells[eligible.front()]){size_t weight=w.second.size();
    for(int a:eligible){auto it=cells[a].find(w.first);if(it==cells[a].end()){weight=0;break;}weight=std::min(weight,it->second.size());}
    if(weight)common[w.first]=weight;
  }
  if(common.empty()){out.reason="各角度箱缺少同日期的共同风速支持";return out;}
  std::set<long long> matchedDays;for(const auto& w:common)matchedDays.insert(w.first.first);out.groups=matchedDays.size();
  double minWind=std::numeric_limits<double>::infinity(),maxWind=-minWind,minCoverage=1;Points points;
  for(auto& a:out.bins){if(std::find(eligible.begin(),eligible.end(),a.index)==eligible.end())continue;
    double sum=0,power=0,wind=0,angle=0,duration=0;size_t retained=0;
    for(const auto& w:common){const auto& group=cells[a.index][w.first];double p=0,v=0,t=0;
      for(auto* b:group){p+=b->power;v+=b->wind;t+=b->angle;duration+=b->duration;}retained+=group.size();
      sum+=w.second;power+=w.second*p/group.size();wind+=w.second*v/group.size();angle+=w.second*t/group.size();}
    a.power=power/sum;a.wind=wind/sum;a.angle=angle/sum;a.coverage=double(retained)/a.blocks;a.matchedBlocks=retained;a.matchedDuration=duration;a.matched=retained>=size_t(c.minBlocks)&&duration>=c.minDuration;
    if(!a.matched){out.reason="共同日期／风速匹配后有效时间块或时长不足";return out;}
    minCoverage=std::min(minCoverage,a.coverage);minWind=std::min(minWind,a.wind);maxWind=std::max(maxWind,a.wind);
    points.push_back({a.angle,a.power});
  }
  out.coverage=minCoverage;out.windMismatch=maxWind-minWind;
  if(minCoverage<c.minMatchedCoverage||out.windMismatch>c.maxWindMismatch){out.reason="共同风速覆盖不足或剩余风速差过大";return out;}
  // Never bridge an unsupported angle gap or infer a maximum beyond observed support.
  for(size_t i=1;i<eligible.size();++i)if(eligible[i]!=eligible[i-1]+1){out.reason="角度支持不连续，请缩小范围或调整分箱";return out;}
  auto top=std::max_element(points.begin(),points.end(),[](Point a,Point b){return a.y<b.y;});
  const size_t peakIndex=size_t(top-points.begin());
  if(peakIndex<2||peakIndex+2>=points.size()){out.reason="观测峰值位于边界，缺少两侧覆盖";return out;}
  // Fit a contiguous five-bin neighbourhood, no high-order extrapolation.
  Points local(points.begin()+peakIndex-2,points.begin()+peakIndex+3);
  try{out.model=regress(local,2);}catch(const std::exception&){out.reason="无法确定局部拟合系数";return out;}
  const auto& q=out.model;const double a=q.coefficients[2],b=q.coefficients[1];
  if(a>=0){out.reason="局部曲线无向下峰值";return out;}
  const double peak=q.origin+q.scale*(-b/(2*a));
  if(peak<=local[1].x||peak>=local[3].x){out.reason="拟合峰值缺少足够两侧支持";return out;}
  const double power=q(peak),gain=power-std::max(q(local.front().x),q(local.back().x));
  if(!std::isfinite(power)||power<=0||gain/power<c.minPeakGain){out.reason="功率平台或峰值过平，角度不可辨识";return out;}
  // Detect separated competing maxima rather than choosing whichever is slightly higher.
  for(size_t i=1;i+1<points.size();++i)
    if(std::abs(int(i)-int(peakIndex))>2&&points[i].y>=points[i-1].y&&points[i].y>=points[i+1].y&&
       points[i].y>=top->y-std::max(1.,std::abs(top->y)*c.minPeakGain)){
      out.reason="存在竞争峰值，请按日期或工况复核";return out;}
  out.peak=peak;out.peakPower=power;out.fitted=sample(local.front().x,local.back().x,[&](double x){return q(x);});
  out.valid=true;out.reason="候选峰值；尚需跨时间组验证";return out;
}
template<class Samples> Result analyze(const Samples& samples,const Params& p,const Config& c,
    double windLow,double windHigh,double windStep,double angleLow,double angleHigh,double angleStep,
    const std::atomic_bool* stop=nullptr) {
  validate(c);Result r;r.input=samples.size();
  if(!c.machineConfirmed||!std::isfinite(p.rated)||!std::isfinite(p.cutIn)||!std::isfinite(p.ratedWind)||!std::isfinite(p.cutOut)||!(p.rated>0&&p.cutIn>=0&&p.ratedWind>p.cutIn&&p.cutOut>p.ratedWind)){
    r.outcome="请确认本机组额定功率、切入／额定／切出风速后启用峰值估计";return r;}
  r.low=std::max(windLow,p.cutIn);r.high=std::min(windHigh,p.cutOut);
  if(r.low>=r.high){r.outcome="分析风速与机组运行范围无交集";return r;}
  // The input retains original anchor indices: skipped/invalid data starts a new block.
  auto makeBlocks=[&](const Config& rules,Result& audit){
  std::vector<Block> blocks;size_t begin=0;
  while(begin<samples.size()){
    check(stop);size_t end=begin+1;
    while(end<samples.size()&&samples[end].day==samples[begin].day&&
      samples[end].time-samples[begin].time<rules.blockSeconds&&
      samples[end].time>samples[end-1].time&&samples[end].time-samples[end-1].time<=rules.maxGapSeconds&&
      samples[end].id.second==samples[end-1].id.second+1)++end;
    const double duration=samples[end-1].time-samples[begin].time;
    if(end-begin<2||duration<rules.blockSeconds*rules.minBlockCoverage){++audit.shortBlocks;begin=end;continue;}
    Bin wind,power;double sinSum=0,cosSum=0;bool outside=false,estimate=true;
    for(size_t i=begin;i<end;++i){const auto& s=samples[i];wind.add(0,s.wind);power.add(0,s.power);
      sinSum+=std::sin(s.angle*pi/180);cosSum+=std::cos(s.angle*pi/180);
      outside|=!s.peakSettled||s.wind<r.low||s.wind>r.high;
      estimate&=s.wind<p.ratedWind&&s.power>=p.rated*rules.minPowerFraction&&s.power<=p.rated*rules.maxPowerFraction;}
    double weight=0,weightedWind=0,weightedPower=0;sinSum=cosSum=0;
    for(size_t i=begin;i+1<end;++i){const double dt=samples[i+1].time-samples[i].time;weight+=dt;
      weightedWind+=dt*samples[i].wind;weightedPower+=dt*samples[i].power;
      sinSum+=dt*std::sin(samples[i].angle*pi/180);cosSum+=dt*std::cos(samples[i].angle*pi/180);}
    const double angle=std::atan2(sinSum,cosSum)*180/pi;Bin angles;
    for(size_t i=begin;i<end;++i){double d=std::remainder(samples[i].angle-angle,360.);angles.add(0,d);}
    if(outside){++audit.outside;begin=end;continue;}
    if(wind.sd()>rules.maxWindSD||power.sd()>p.rated*rules.maxPowerSD||angles.sd()>rules.maxAngleSD){++audit.unstableBlocks;begin=end;continue;}
    blocks.push_back({samples[begin].time,weightedWind/weight,angle,weightedPower/weight,duration,samples[begin].day,estimate});++audit.stableBlocks;if(!estimate)++audit.displayOnlyBlocks;begin=end;
  }
    return blocks;
  };
  const auto blocks=makeBlocks(c,r);Result secondaryAudit;Config doubled=c;doubled.blockSeconds*=2;
  const auto longerBlocks=makeBlocks(doubled,secondaryAudit);
  const int count=int(std::ceil((windHigh-windLow)/windStep));size_t reliable=0;
  for(int k=0;k<count;++k){check(stop);double lo=std::max(r.low,windLow+k*windStep),hi=std::min(r.high,windLow+(k+1)*windStep);
    if(lo>=hi)continue;
    std::vector<Block> band,displayOnly;for(const auto& b:blocks)if(idx(b.wind,windLow,windHigh,windStep)==k){if(b.estimate)band.push_back(b);else displayOnly.push_back(b);}
    if(band.empty()&&!displayOnly.empty()){
      auto display=curve(displayOnly,lo,hi,k,angleLow,angleHigh,angleStep,c,stop);
      display.valid=false;display.fitted.clear();display.peak=display.peakPower=missing();
      display.reason="额定以上或功率比例范围外，仅展示稳定分箱，不估计峰值";
      r.bands.push_back(std::move(display));continue;}

    auto out=curve(band,lo,hi,k,angleLow,angleHigh,angleStep,c,stop);
    if(out.valid){
      // Angle-bin sensitivity must be identifiable too; no silent adaptive merging.
      auto coarse=curve(band,lo,hi,k,angleLow,angleHigh,2*angleStep,c,stop);
      if(!coarse.valid){out.valid=false;out.reason="候选峰值对角度分箱敏感，建议补充数据";}
      else{out.sensitivity=std::abs(out.peak-coarse.peak);if(out.sensitivity>c.maxSensitivity){out.valid=false;out.reason="分箱变化后峰值不稳定";}}
    }
    if(out.valid){std::vector<Block> longer;
      for(const auto& b:longerBlocks)if(b.estimate&&idx(b.wind,windLow,windHigh,windStep)==k)longer.push_back(b);
      auto fit=curve(longer,lo,hi,k,angleLow,angleHigh,angleStep,c,stop);
      if(!fit.valid||std::abs(fit.peak-out.peak)>c.maxSensitivity){out.valid=false;out.reason="时间块加倍后峰值不稳定或有效量不足";}
      else out.sensitivity=std::max(out.sensitivity,std::abs(fit.peak-out.peak));
    }
    if(out.valid&&out.groups<size_t(c.minGroups)){out.valid=false;out.reason="候选峰值仅供观察；独立日期不足";}
    if(out.valid){
      std::map<long long,std::vector<Block>> byDay;for(const auto& b:band)byDay[b.day].push_back(b);
      std::vector<long long> keys;for(const auto& g:byDay)keys.push_back(g.first);
      bool dayConflict=false;
      for(const auto& group:byDay){check(stop);std::vector<Block> remaining;
        for(const auto& b:band)if(b.day!=group.first)remaining.push_back(b);
        auto fit=curve(remaining,lo,hi,k,angleLow,angleHigh,angleStep,c,stop);
        if(!fit.valid||std::abs(fit.peak-out.peak)>c.maxSensitivity){dayConflict=true;break;}}
      if(dayConflict){out.valid=false;out.reason="移除单日数据后峰值不稳定";out.fitted.clear();r.bands.push_back(std::move(out));continue;}
      std::mt19937 rng(560028+k);std::uniform_int_distribution<size_t> pick(0,keys.size()-1);std::vector<double> peaks;
      for(int n=0;n<c.bootstrap;++n){check(stop);std::vector<Block> resampled;
        for(size_t d=0;d<keys.size();++d){const auto& group=byDay[keys[pick(rng)]];resampled.insert(resampled.end(),group.begin(),group.end());}
        const auto fit=curve(resampled,lo,hi,k,angleLow,angleHigh,angleStep,c,stop);if(fit.valid)peaks.push_back(fit.peak);}
      if(peaks.size()<size_t(.8*c.bootstrap)){out.valid=false;out.reason="按日期重采样时峰值不稳定";}
      else{std::sort(peaks.begin(),peaks.end());out.ciLow=peaks[size_t(.025*(peaks.size()-1))];out.ciHigh=peaks[size_t(.975*(peaks.size()-1))];
        if(out.ciHigh-out.ciLow>c.maxIntervalWidth){out.valid=false;out.reason="候选角度不确定区间过宽";}
        else{out.reason="跨日期重采样和分箱检查通过；仅为功率最优候选角";++reliable;}}
    }
    if(!out.valid)out.fitted.clear();r.bands.push_back(std::move(out));
  }
  r.outcome=reliable?"存在通过检查的候选角度；请结合残差与正负配对复核":"当前数据不足以稳定识别最佳角度；可查看分箱趋势或配对结果";
  return r;
}
}

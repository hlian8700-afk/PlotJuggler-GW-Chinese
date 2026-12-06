#pragma once
#include "bladescope_fit_math.h"
#include "bladescope_yaw_peak.h"
#include <tuple>
#include <functional>

namespace BladeYaw
{
using namespace BladeFit;
struct Config
{
  BladeYawPeak::Config peak;bool simpleMode=false;
  double windLow=6,windHigh=9,windStep=1,angleLow=-20,angleHigh=20,angleStep=1;
  double baselineLow=-2,baselineHigh=2,minBaselinePower=100;
  double positiveLow=4,positiveHigh=8,negativeLow=-8,negativeHigh=-4,pairStep=1;
  double physicalWindHigh=60,physicalPowerLow=0,physicalPowerHigh=20000;
  double deadband=1,minCoverage=.5,mixedFraction=.3;
  int minSamples=20,baselineMode=0;
  double sectorStart=0,sectorEnd=360;
  bool sectorCustom=false;
  bool pitchFilter=false,pitchSensitivity=true;double pitchLow=-1,pitchHigh=0;
  bool steady=false;
  bool mirror=true,poolDates=false,groupDates=true,rejectYaw=false;
};
enum Rejection { Time,Alignment,Nonfinite,Physical,State,Fault,Curtailment,Transition,YawActive,Window,PitchMissing,PitchTime,PitchRange,RejectionCount };
inline const char* reasonName(int i)
{
  static const char* names[]={"时间无效或范围外","时间匹配失败","必需信号非有限值","物理范围外",
    "运行状态不符","故障或标志无效","限功率或标志无效","启停或标志无效","偏航活动或标志无效","分析窗口外","桨距角缺测或非有限值","桨距角时间匹配失败","桨距角范围外"};
  return names[i];
}
struct Sample
{
  double time,wind,angle,power,baseline=missing(),residual=missing(),percent=missing();
  long long day;int windBin;SampleId id;bool peakSettled=true;double direction=missing();
};
struct Stats
{
  Bin wind,power,residual,percent,angle;
  void add(const Sample& s){
    wind.add(0,s.wind);power.add(0,s.power);angle.add(0,s.angle);
    if(std::isfinite(s.residual))residual.add(0,s.residual);
    if(std::isfinite(s.percent))percent.add(0,s.percent);
  }
};
using BaseKey=std::pair<long long,int>;
using CellKey=std::tuple<long long,int,int>;
struct Cell
{
  long long day;int windBin,pairBin;Stats positive,negative;
  size_t weight=0;std::string reason;
};
struct ResidualBin
{
  long long day;int windBin,angleBin;Stats stats;
};
struct Result
{
  Config config;Params filters;BladeYawPeak::Result peak,customPeak;
  std::array<BladeYawPeak::Result,8> sectorPeaks;size_t missingDirection=0;
  size_t unstable=0,steadyMissing=0,relaxedAccepted=0;
  size_t input=0,accepted=0,missingBaseline=0,sparseBaseline=0,excludedPercent=0;
  size_t zeroAngle=0,outsidePairs=0,pairCandidates=0,unmatched=0;
  std::array<size_t,RejectionCount> rejected{};
  std::vector<Sample> samples;
  std::vector<size_t> display;
  std::map<BaseKey,Bin> baselines;
  std::vector<Cell> cells;
  std::vector<ResidualBin> bins;
  std::set<long long> days;
  std::vector<std::string> unavailable;
  bool derivedAngle=false; size_t setpointLimited=0;
  double first=missing(),last=missing(),maxPowerLag=0,maxAngleLag=0;
};
inline void canceled(const std::atomic_bool* flag){if(flag&&flag->load())throw std::runtime_error("计算已取消");}
inline double normalize(double angle)
{
  double value=std::fmod(angle+180.,360.);if(value<0)value+=360.;value-=180.;
  return value==0?0:value;
}
inline int binCount(double lo,double hi,double step,bool exact=false)
{
  if(!std::isfinite(lo)||!std::isfinite(hi)||!std::isfinite(step)||step<=0||hi<=lo)
    throw std::runtime_error("M56 区间和步长须为有效数值，且下限小于上限");
  const double count=(hi-lo)/step;
  if(count>10000)throw std::runtime_error("M56 单维箱数不能超过 10000");
  if(exact&&std::abs(count-std::round(count))>1e-7)
    throw std::runtime_error("配对区间宽度须为细分步长的整数倍");
  return int(std::ceil(count-1e-10));
}
inline int index(double value,double lo,double hi,double step)
{
  if(value<lo||value>hi)return -1;
  return std::min(binCount(lo,hi,step)-1,int(std::floor((value-lo)/step+1e-10)));
}
inline std::pair<double,double> negativeRange(const Config& c)
{return c.mirror?std::make_pair(-c.positiveHigh,-c.positiveLow):std::make_pair(c.negativeLow,c.negativeHigh);}
inline bool inSector(double angle,double start,double end){
  if(!std::isfinite(angle))return false;
  const auto wrap=[](double v){v=std::fmod(v,360.);return v<0?v+360:v;};
  if(std::abs(end-start)>=360)return true;
  const double span=wrap(end-start),offset=wrap(angle-start);
  return span>0&&offset<span;
}
inline void validate(const Config& c,const Params& p)
{
  BladeYawPeak::validate(c.peak);
  if(c.pitchFilter&&(!std::isfinite(c.pitchLow)||!std::isfinite(c.pitchHigh)||c.pitchLow>c.pitchHigh))
    throw std::runtime_error("桨距角下限须小于或等于上限");
  if(!std::isfinite(c.sectorStart)||!std::isfinite(c.sectorEnd)||c.sectorStart==c.sectorEnd)
    throw std::runtime_error("自定义风向范围须非空，可跨0度");
  binCount(c.windLow,c.windHigh,c.windStep);binCount(c.angleLow,c.angleHigh,c.angleStep);
  if(c.simpleMode){
    if(c.windLow<0||c.angleLow< -180||c.angleHigh>=180||!std::isfinite(p.tolerance)||p.tolerance<0||p.end<p.start)
      throw std::runtime_error("请检查风速／角度范围和时间匹配参数");
    return;
  }
  binCount(c.positiveLow,c.positiveHigh,c.pairStep,true);
  auto negative=negativeRange(c);binCount(negative.first,negative.second,c.pairStep,true);
  if(c.windLow<=0||c.angleLow< -180||c.angleHigh>=180||c.positiveLow<0||c.positiveHigh>=180||
     negative.first< -180||negative.second>0||
     std::abs((c.positiveHigh-c.positiveLow)-(negative.second-negative.first))>1e-6)
    throw std::runtime_error("请检查风速范围、正负配对区间方向和等宽关系");
  if(c.positiveLow<c.angleLow||c.positiveHigh>c.angleHigh||negative.first<c.angleLow||negative.second>c.angleHigh)
    throw std::runtime_error("配对区间须位于分析角度范围内");
  if(!std::isfinite(c.baselineLow)||!std::isfinite(c.baselineHigh)||c.baselineLow>c.baselineHigh||
     c.baselineLow<c.angleLow||c.baselineHigh>c.angleHigh||c.baselineMode<0||c.baselineMode>1||
     c.minSamples<1||!std::isfinite(c.minBaselinePower)||c.minBaselinePower<0||
     !std::isfinite(c.physicalWindHigh)||c.physicalWindHigh<c.windHigh||
     !std::isfinite(c.physicalPowerLow)||!std::isfinite(c.physicalPowerHigh)||c.physicalPowerHigh<=c.physicalPowerLow||
     !std::isfinite(c.deadband)||c.deadband<0||!std::isfinite(c.minCoverage)||c.minCoverage<0||c.minCoverage>1||
     !std::isfinite(c.mixedFraction)||c.mixedFraction<=0||c.mixedFraction>.5||
     !std::isfinite(p.tolerance)||p.tolerance<0||p.end<p.start)
    throw std::runtime_error("请检查 M56 基线、样本数、物理范围、时间和结论阈值");
  if(c.baselineMode==1){
    if(p.reference.size()<2)throw std::runtime_error("请先导入标准功率曲线");
    for(size_t i=0;i<p.reference.size();++i)
      if(!std::isfinite(p.reference[i].x)||!std::isfinite(p.reference[i].y)||
         (i&&p.reference[i].x<=p.reference[i-1].x))throw std::runtime_error("标准功率曲线须按风速严格递增");
  }
}
struct Aggregate
{
  double positive=0,negative=0,delta=0,windDelta=0,residualDelta=missing(),percentDelta=missing(),coverage=0;
  size_t weight=0,eligible=0,candidates=0,matched=0,positiveCells=0,negativeCells=0;
  std::string outcome;
};
inline Aggregate aggregate(const Result& r,int windBand=-1,int pairBand=-1)
{
  Aggregate a;double residualSum=0,percentSum=0;size_t residualWeight=0,percentWeight=0;
  for(const auto& c:r.cells){
    if((windBand>=0&&c.windBin!=windBand)||(pairBand>=0&&c.pairBin!=pairBand))continue;
    a.candidates+=c.positive.power.n+c.negative.power.n;
    if(!c.weight)continue;
    ++a.eligible;a.matched+=c.positive.power.n+c.negative.power.n;a.weight+=c.weight;
    const double delta=c.positive.power.y-c.negative.power.y;
    a.positive+=c.weight*c.positive.power.y;a.negative+=c.weight*c.negative.power.y;
    a.windDelta+=c.weight*(c.positive.wind.y-c.negative.wind.y);
    a.positiveCells+=delta>r.config.deadband;a.negativeCells+=delta< -r.config.deadband;
    if(c.positive.residual.n==c.positive.power.n&&c.negative.residual.n==c.negative.power.n){
      residualSum+=c.weight*(c.positive.residual.y-c.negative.residual.y);residualWeight+=c.weight;
    }
    if(c.positive.percent.n==c.positive.power.n&&c.negative.percent.n==c.negative.power.n){
      percentSum+=c.weight*(c.positive.percent.y-c.negative.percent.y);percentWeight+=c.weight;
    }
  }
  a.coverage=a.candidates?double(a.matched)/a.candidates:0;
  if(a.weight){a.positive/=a.weight;a.negative/=a.weight;a.windDelta/=a.weight;a.delta=a.positive-a.negative;}
  if(residualWeight)a.residualDelta=residualSum/residualWeight;
  if(percentWeight)a.percentDelta=percentSum/percentWeight;
  if(!a.weight||a.coverage<r.config.minCoverage)a.outcome="覆盖不足";
  else if(a.positiveCells>=a.eligible*r.config.mixedFraction&&a.negativeCells>=a.eligible*r.config.mixedFraction)a.outcome="不同运行条件下结果不一致";
  else if(a.delta>r.config.deadband)a.outcome="正侧平均功率较高";
  else if(a.delta< -r.config.deadband)a.outcome="负侧平均功率较高";
  else a.outcome="功率差处于死区内";
  return a;
}
template<class Day> Result analyze(const Channels& channels,const Params& p,const Config& c,
                                   const Masks& excluded,Day day,const std::atomic_bool* stop=nullptr)
{
  validate(c,p);canceled(stop);Result r;r.config=c;r.filters=p;
  r.derivedAngle=channels[Yaw].empty();
  if(r.derivedAngle&&(channels[Direction].empty()||channels[NacelleHeading].empty()))throw std::runtime_error("请关联带符号对风角，或同基准绝对风向和机舱方位角");
  for(int role:{int(Wind),int(Power)})if(channels[role].empty())throw std::runtime_error("M56 需要风速、有功功率和带符号对风角度");
  for(const auto& channel:channels)
    for(size_t i=1;i<channel.size();++i)
      if(!std::isfinite(channel[i].x)||channel[i].x<channel[i-1].x)throw std::runtime_error("测点时间须有限且非递减，请重新导入排序");
  if(c.pitchFilter&&channels[Pitch].empty())throw std::runtime_error("已启用桨距角筛选，请在测点关联中选择桨距角");
  if(p.filterState&&channels[Status].empty())throw std::runtime_error("已启用状态筛选，请关联运行状态");
  if(c.rejectYaw&&channels[YawActiveFlag].empty())throw std::runtime_error("请关联偏航运行信号");
  for(int role:{int(FaultFlag),int(CurtailFlag),int(TransitionFlag)})
    if(channels[role].empty())r.unavailable.push_back(std::string(role==FaultFlag?"故障":role==CurtailFlag?"限功率":"启停")+"标志未关联");
  if(!c.rejectYaw)r.unavailable.push_back("未启用偏航活动筛选");
  auto cadence=[](const Points& points){
    std::vector<double> deltas;
    for(size_t i=1;i<points.size()&&deltas.size()<4096;++i)
      if(points[i].x>points[i-1].x)deltas.push_back(points[i].x-points[i-1].x);
    if(deltas.empty())return missing();
    auto mid=deltas.begin()+deltas.size()/2;std::nth_element(deltas.begin(),mid,deltas.end());return *mid;
  };
  const double directionCadence=cadence(channels[Direction]),pitchCadence=cadence(channels[Pitch]);
  const double powerCadence=cadence(channels[Power]),angleCadence=cadence(channels[r.derivedAngle?Direction:Yaw]),headingCadence=cadence(channels[NacelleHeading]);
  std::array<size_t,NRoles> cursors{};double lastYaw=missing();
  for(size_t i=0;i<channels[Wind].size();++i){
    if(i%4096==0)canceled(stop);
    ++r.input;
    const auto anchor=channels[Wind][i];const double t=anchor.x;
    if(!std::isfinite(t)||t<p.start||t>p.end||excluded.count({Wind,i})||!passesWorkspaceFilters(p,t)){++r.rejected[Time];continue;}
    auto read=[&](int role){return role==Wind?anchor.y:match(channels[role],cursors[role],t,p.tolerance,role>=Status&&role<=YawActiveFlag);};
    auto alignmentLag=[&](int role,double cadence){
      read(role);size_t n=cursors[role];const auto& ch=channels[role];
      if(t<ch.front().x||t>ch.back().x)return missing();
      if(n&&n<ch.size()&&ch[n].x!=t&&std::isfinite(cadence)&&ch[n].x-ch[n-1].x>3*cadence)return missing();
      if(n&&(n==ch.size()||(ch[n].x!=t&&t-ch[n-1].x<=ch[n].x-t)))--n;
      return std::abs(ch[n].x-t);
    };
    const double powerLag=alignmentLag(Power,powerCadence),angleLag=alignmentLag(r.derivedAngle?Direction:Yaw,angleCadence);
    const double headingLag=r.derivedAngle?alignmentLag(NacelleHeading,headingCadence):0;
    if(!(powerLag<=p.tolerance&&angleLag<=p.tolerance&&headingLag<=p.tolerance)){++r.rejected[Alignment];continue;}
    if(c.pitchFilter){
      const double lag=alignmentLag(Pitch,pitchCadence);
      if(!(lag<=p.tolerance)){++r.rejected[PitchTime];continue;}
      const double pitch=read(Pitch);
      if(!std::isfinite(pitch)){++r.rejected[PitchMissing];continue;}
      if(pitch<c.pitchLow||pitch>c.pitchHigh){++r.rejected[PitchRange];continue;}
    }
    const double wind=anchor.y,power=read(Power),rawAngle=r.derivedAngle?read(Direction)-read(NacelleHeading):read(Yaw);
    if(!std::isfinite(wind)||!std::isfinite(power)||!std::isfinite(rawAngle)){++r.rejected[Nonfinite];continue;}
    const double angle=normalize(rawAngle);
    bool physical=wind<0||wind>c.physicalWindHigh||power<c.physicalPowerLow||power>c.physicalPowerHigh;
    for(const auto& limit:p.limits){const double v=read(limit.first);physical|=!std::isfinite(v)||v<limit.second.first||v>limit.second.second;}
    if(physical){++r.rejected[Physical];continue;}
    if(p.filterState&&read(Status)!=p.normal){++r.rejected[State];continue;}
    bool flagged=false;
    if(p.rejectFlags)for(int role:{int(FaultFlag),int(CurtailFlag),int(TransitionFlag)}){
      if(channels[role].empty())continue;
      if(read(role)!=0){++r.rejected[role==FaultFlag?Fault:role==CurtailFlag?Curtailment:Transition];flagged=true;break;}
    }
    if(flagged)continue;
    if(p.rejectFlags&&!channels[PowerLimitKW].empty()&&p.rated>0){
      const double setpoint=read(PowerLimitKW);
      if(std::isfinite(setpoint)&&setpoint>=0&&setpoint<.95*p.rated&&std::abs(power-setpoint)<=.02*p.rated){
        ++r.rejected[Curtailment];++r.setpointLimited;continue;
      }
    }
    if(c.rejectYaw&&read(YawActiveFlag)!=0){lastYaw=t;++r.rejected[YawActive];continue;}
    if(wind<c.windLow||wind>c.windHigh||angle<c.angleLow||angle>c.angleHigh){++r.rejected[Window];continue;}
    Sample s{t,wind,angle,power,missing(),missing(),missing(),day(t),index(wind,c.windLow,c.windHigh,c.windStep),{Wind,i}};
    s.direction=read(Direction);
    if(!std::isfinite(s.direction))++r.missingDirection;
    s.peakSettled=!c.rejectYaw||!std::isfinite(lastYaw)||t-lastYaw>=c.peak.settleSeconds;
    r.maxPowerLag=std::max(r.maxPowerLag,powerLag);r.maxAngleLag=std::max({r.maxAngleLag,angleLag,headingLag});
    r.samples.push_back(s);r.days.insert(s.day);++r.accepted;
    if(!std::isfinite(r.first))r.first=t;
    r.last=t;
    if(c.baselineMode==0&&angle>=c.baselineLow&&angle<=c.baselineHigh)
      r.baselines[{c.poolDates?0:s.day,s.windBin}].add(wind,power);
  }
  canceled(stop);std::map<CellKey,Stats> angleBins;std::map<CellKey,Cell> cells;
  const auto neg=negativeRange(c);
  for(size_t i=0;i<r.samples.size();++i){
    if(i%4096==0)canceled(stop);
    auto& s=r.samples[i];
    if(c.baselineMode==1)s.baseline=interpolate(p.reference,s.wind);
    else{
      auto it=r.baselines.find({c.poolDates?0:s.day,s.windBin});
      if(it==r.baselines.end())++r.missingBaseline;
      else if(it->second.n<size_t(c.minSamples))++r.sparseBaseline;
      else s.baseline=it->second.y;
    }
    if(c.baselineMode==1&&!std::isfinite(s.baseline))++r.missingBaseline;
    if(std::isfinite(s.baseline)){
      s.residual=s.power-s.baseline;
      if(s.baseline>c.minBaselinePower)s.percent=100*s.residual/s.baseline;
    }
    if(!std::isfinite(s.percent))++r.excludedPercent;
    const long long group=c.groupDates?s.day:0;
    angleBins[{group,s.windBin,index(s.angle,c.angleLow,c.angleHigh,c.angleStep)}].add(s);
    if(s.angle==0){++r.zeroAngle;continue;}
    int pair=-1;
    if(s.angle>0)pair=index(s.angle,c.positiveLow,c.positiveHigh,c.pairStep);
    else if(s.angle>=neg.first&&s.angle<=neg.second)pair=index(-s.angle,-neg.second,-neg.first,c.pairStep);
    if(pair<0){++r.outsidePairs;continue;}
    ++r.pairCandidates;auto& cell=cells[{group,s.windBin,pair}];
    cell.day=group;cell.windBin=s.windBin;cell.pairBin=pair;
    (s.angle>0?cell.positive:cell.negative).add(s);
  }
  canceled(stop);
  for(auto& entry:cells){
    auto& cell=entry.second;const size_t a=cell.positive.power.n,b=cell.negative.power.n;
    if(!a)cell.reason="缺少正侧";else if(!b)cell.reason="缺少负侧";
    else if(a<size_t(c.minSamples))cell.reason="正侧样本不足";
    else if(b<size_t(c.minSamples))cell.reason="负侧样本不足";
    else{cell.weight=std::min(a,b);cell.reason="有效";}
    if(!cell.weight)r.unmatched+=a+b;
    r.cells.push_back(cell);
  }
  for(const auto& entry:angleBins)r.bins.push_back({std::get<0>(entry.first),std::get<1>(entry.first),std::get<2>(entry.first),entry.second});
  // Stable time-stratified display copy retains residual extremes in each block.
  const size_t block=std::max<size_t>(1,(r.samples.size()+4999)/5000);
  for(size_t begin=0;begin<r.samples.size();begin+=block){
    canceled(stop);const size_t end=std::min(r.samples.size(),begin+block);size_t low=begin,high=begin;
    for(size_t i=begin;i<end;++i)if(std::isfinite(r.samples[i].residual)){
      if(!std::isfinite(r.samples[low].residual)||r.samples[i].residual<r.samples[low].residual)low=i;
      if(!std::isfinite(r.samples[high].residual)||r.samples[i].residual>r.samples[high].residual)high=i;
    }
    std::set<size_t> keep{begin,end-1,low,high};r.display.insert(r.display.end(),keep.begin(),keep.end());
  }
  if(c.steady){
    std::map<long long,std::vector<size_t>> windows;
    for(size_t i=0;i<r.samples.size();++i)windows[(long long)std::floor(r.samples[i].time/60)].push_back(i);
    size_t pitchCursor=0,speedCursor=0;
    const int speedRole=p.generator?Generator:Rotor;
    for(const auto& window:windows){
      canceled(stop);Bin winds,powers,pitches,speeds;bool complete=true;
      double largestGap=0,previous=missing();
      for(auto i:window.second){
        const auto& v=r.samples[i];winds.add(0,v.wind);powers.add(0,v.power);
        if(std::isfinite(previous))largestGap=std::max(largestGap,v.time-previous);previous=v.time;
        double pitch=match(channels[Pitch],pitchCursor,v.time,p.tolerance,false);
        double speed=match(channels[speedRole],speedCursor,v.time,p.tolerance,false);
        complete&=std::isfinite(pitch)&&std::isfinite(speed);
        if(std::isfinite(pitch))pitches.add(0,pitch);if(std::isfinite(speed))speeds.add(0,speed);
      }
      const double span=r.samples[window.second.back()].time-r.samples[window.second.front()].time;
      const bool stable=complete&&span>=45&&largestGap<=15&&winds.sd()<=.5&&pitches.sd()<=1&&
        speeds.y>0&&speeds.sd()/speeds.y<=.05&&p.rated>0&&powers.sd()/p.rated<=.05;
      for(auto i:window.second)if(!stable){r.samples[i].peakSettled=false;++r.unstable;if(!complete)++r.steadyMissing;}
    }
  }
  r.peak=BladeYawPeak::analyze(r.samples,p,c.peak,c.windLow,c.windHigh,c.windStep,c.angleLow,c.angleHigh,c.angleStep,stop,c.baselineLow,c.baselineHigh,c.minBaselinePower);
  if(!channels[Direction].empty()){
    std::array<std::vector<Sample>,8> sectors;std::vector<Sample> custom;
    size_t directionCursor=0;
    for(const auto& value:r.samples){
      canceled(stop);auto sample=value;
      // Direction also requires overlap, time tolerance and no interpolation across gaps.
      const auto& stream=channels[Direction];
      if(sample.time<stream.front().x||sample.time>stream.back().x)continue;
      match(stream,directionCursor,sample.time,p.tolerance,false);
      if(directionCursor&&directionCursor<stream.size()&&stream[directionCursor].x!=sample.time&&
         std::isfinite(directionCadence)&&stream[directionCursor].x-stream[directionCursor-1].x>3*directionCadence)continue;
      for(int k=0;k<8;++k)if(inSector(sample.direction,k*45-22.5,k*45+22.5)){sectors[k].push_back(sample);break;}
      if(inSector(sample.direction,c.sectorStart,c.sectorEnd))custom.push_back(sample);
    }
    auto compute=[&](const std::vector<Sample>& values){
      return BladeYawPeak::analyze(values,p,c.peak,c.windLow,c.windHigh,c.windStep,c.angleLow,c.angleHigh,c.angleStep,stop,c.baselineLow,c.baselineHigh,c.minBaselinePower,&r.peak.referenceWind);
    };
    for(int k=0;k<8;++k)r.sectorPeaks[k]=compute(sectors[k]);
    r.customPeak=compute(custom);
  }
  if(c.steady&&r.peak.bands.empty()&&r.unstable)
    r.peak.outcome=r.steadyMissing?"稳态识别缺少桨距或转速，未生成峰值曲线；请关联测点或关闭稳态识别":"当前片段未通过稳态检查；可关闭稳态识别查看全部趋势";

  if(c.pitchFilter&&c.pitchSensitivity){
    Config wider=c;wider.pitchSensitivity=false;wider.pitchLow-=.25;wider.pitchHigh+=.25;
    auto relaxed=analyze(channels,p,wider,excluded,day,stop);
    r.relaxedAccepted=relaxed.accepted;
    auto compare=[&](BladeYawPeak::Result& result,const BladeYawPeak::Result& reference){
      for(auto& band:result.bands)if(band.valid){
        const auto it=std::find_if(reference.bands.begin(),reference.bands.end(),[&](const BladeYawPeak::Band& b){return b.index==band.index;});
        if(it!=reference.bands.end()&&it->valid){
          band.pitchShift=std::abs(band.peak-it->peak);
          if(band.pitchShift>c.angleStep){band.repeated=false;band.reason="对桨距角范围敏感";}
        }else{band.repeated=false;band.reason="放宽桨距范围后峰位未复现";}
      }
    };
    compare(r.peak,relaxed.peak);compare(r.customPeak,relaxed.customPeak);
    for(int k=0;k<8;++k)compare(r.sectorPeaks[k],relaxed.sectorPeaks[k]);
  }
  return r;
}
}


#pragma once
#include "bladescope_fit_math.h"
#include <tuple>

// Display all valid bins first. Local peaks are descriptive references, not calibration.
namespace BladeYawPeak {
using namespace BladeFit;
struct Config { double settleSeconds=60; }; // Legacy settling remains available to other M56 views.
struct AngleBin {
  int index=0;double angle=0,power=0,wind=0,sd=0;
  size_t samples=0,blocks=0; double matched=missing(), relative=missing(), matchedWind=missing(), noise=0; // Original records and occupied equal-time buckets.
  size_t flagged=0;
};
struct Band {
  int index=0;double low=0,high=0,peak=missing(),peakPower=missing(),windMismatch=missing();
  size_t samples=0,blocks=0,groups=0;bool valid=false;std::string reason;
  std::vector<AngleBin> bins;Points fitted;
  double baseline=missing(),rSquared=missing(),timeCheck=missing(),cosinePeak=missing();
  double pitchShift=missing();
  double shiftedPeak=missing(), coveredSeconds=0; size_t segments=0;
  bool repeated=false;
};
inline std::string state(const Band& b){
  if(!b.valid)return "仅展示趋势";
  if(b.repeated)return "复核通过";
  if(b.reason.find("敏感")!=std::string::npos||b.reason.find("不一致")!=std::string::npos||b.reason.find("未复现")!=std::string::npos)return "候选角不稳定";
  return "候选角，待复核";
}
struct Result {
  std::map<int,std::map<int,Bin>> referenceWind;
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
  for(const auto& bin:band.bins)if(bin.blocks>=3&&std::isfinite(bin.matched))eligible.push_back(&bin);
  if(p.rated>0 && !band.bins.empty() && std::all_of(band.bins.begin(),band.bins.end(),[&](const AngleBin& b){return b.power>=.95*p.rated;})){
    band.reason="功率接近额定平台，峰位不可分辨";return;}
  if(eligible.size()<5){band.reason="共同风速覆盖或有效角度箱不足";return;}
  const auto top=std::max_element(eligible.begin(),eligible.end(),[](const auto* a,const auto* b){return a->matched<b->matched;});
  const double bottom=(*std::min_element(eligible.begin(),eligible.end(),[](auto a,auto b){return a->matched<b->matched;}))->matched;
  if((*top)->matched-bottom<=std::max(1.,.001*std::abs((*top)->matched))){
    band.reason="功率平台，峰位不可分辨；原因待核实";return;}
  const auto center=size_t(top-eligible.begin());
  if(center<2||center+2>=eligible.size()){band.reason="仅展示分箱趋势：最高功率位于观测边界";return;}
  Points local;double minWind=std::numeric_limits<double>::infinity(),maxWind=-minWind;
  for(size_t i=center-2;i<=center+2;++i){
    if(i>center-2&&eligible[i]->index!=eligible[i-1]->index+1){band.reason="仅展示分箱趋势：峰值附近存在缺箱";return;}
    const auto& b=*eligible[i];local.push_back({b.angle,b.matched});minWind=std::min(minWind,b.matchedWind);maxWind=std::max(maxWind,b.matchedWind);
  }
  band.windMismatch=maxWind-minWind;
  if(band.windMismatch>.2){band.reason="仅展示分箱趋势：角度组平均风速差超过0.2 m/s";return;}
  const double topPower=(*top)->matched;
  if((p.ratedWind>0&&maxWind>=p.ratedWind)||(p.rated>0&&topPower>=.95*p.rated)){
    band.reason="功率平台／接近额定区，仅展示分箱趋势";return;}
  if(topPower<=0||(p.rated>0&&topPower<.05*p.rated)){band.reason="低功率区，仅展示分箱趋势";return;}
  Polynomial model;try{model=regress(local,2);}catch(...){return;}
  const double a=model.coefficients[2],b=model.coefficients[1];
  if(!(a<0)){band.reason="未形成向下峰值，仅展示分箱趋势";return;}
  const double peak=model.origin-model.scale*b/(2*a),power=model(peak);
  if(!std::isfinite(peak)||!std::isfinite(power)||power<=0||peak<=local[1].x||peak>=local[3].x){band.reason="峰值缺少两侧支持，仅展示分箱趋势";return;}
  const double gain=power-std::max(model(local.front().x),model(local.back().x));
  double noise=0,mean=0,sse=0,total=0;
  for(size_t i=center-2;i<=center+2;++i)noise=std::max(noise,eligible[i]->noise);
  for(const auto& pt:local)mean+=pt.y/local.size();
  for(const auto& pt:local){sse+=std::pow(model(pt.x)-pt.y,2);total+=std::pow(pt.y-mean,2);}
  if(total>0)band.rSquared=1-sse/total;
  if(gain<=std::max(.001*power,2*noise)){band.reason="功率曲线过平，仅展示分箱趋势";return;}
  for(size_t i=1;i+1<eligible.size();++i)
    if(std::abs(int(i)-int(center))>2&&eligible[i]->matched>=eligible[i-1]->matched&&eligible[i]->matched>=eligible[i+1]->matched&&eligible[i]->matched>=topPower-std::max(1.,.002*topPower)){
      band.reason="存在多个相近峰值，仅展示分箱趋势";return;}
  band.valid=true;band.peak=peak;band.peakPower=power;
  band.fitted=sample(local.front().x,local.back().x,[&](double x){return model(x);});
  band.reason="局部候选角，待跨时段复核";
}
// Standardize each angle to the same near-zero wind distribution.
using WindCells=std::map<int,Bin>;
inline void standardize(AngleBin& out,const WindCells& cells,const WindCells& reference,double minimumPower){
  size_t support=0;
  for(const auto& entry:reference)if(entry.second.n>=3)support+=entry.second.n;
  if(!support)return;
  double power=0,wind=0,base=0,variance=0;
  for(const auto& entry:reference){
    if(entry.second.n<3)continue;
    auto it=cells.find(entry.first);
    if(it==cells.end()||it->second.n<3)return;
    const double weight=double(entry.second.n)/support;
    const Bin& cell=it->second;
    power+=weight*cell.y;wind+=weight*cell.x;base+=weight*entry.second.y;
    variance+=weight*weight*cell.sd()*cell.sd()/cell.n;
  }
  out.matched=power;out.matchedWind=wind;out.noise=std::sqrt(variance);
  if(base>std::max(0.,minimumPower))out.relative=100*(power/base-1);
}
// Fixed-exponent sensitivity check over observed angles only.
inline double cosineCheck(const Band& band,double step){
  Points pts;
  for(const auto& b:band.bins)if(std::isfinite(b.matched))pts.push_back({b.angle,b.matched});
  if(pts.size()<7||band.peak-pts.front().x<8||pts.back().x-band.peak<8||pts.back().x-pts.front().x>=85)return missing();
  double best=std::numeric_limits<double>::infinity(),angle=missing();
  for(int i=1;i<80;++i){
    const double center=pts.front().x+(pts.back().x-pts.front().x)*i/80.;
    double xy=0,xx=0,yy=0;
    for(const auto& pt:pts){const double x=std::pow(std::cos((pt.x-center)*pi/180),3);
      xy+=x*pt.y;xx+=x*x;yy+=pt.y*pt.y;}
    const double err=yy-xy*xy/xx;
    if(err<best){best=err;angle=center;}
  }
  return angle;
}
template<class Samples> Result analyze(const Samples& samples,const Params& p,const Config&,
    double windLow,double windHigh,double windStep,double angleLow,double angleHigh,double angleStep,
    const std::atomic_bool* stop=nullptr,double zeroLow=-2,double zeroHigh=2,double minimumPower=100,const std::map<int,std::map<int,Bin>>* commonReference=nullptr) {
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
  using CellKey=std::pair<int,int>;
  std::map<CellKey,std::array<WindCells,3>> detailed;
  std::map<int,WindCells> reference;
  // Quality flags only: preserve all measured values and the original means.
  std::map<std::tuple<int,int,int>,std::vector<double>> quality;
  std::map<CellKey,WindCells> shifted;
  std::map<CellKey,Bin> shiftedAngles;
  std::map<int,std::set<size_t>> segmentIds;
  std::map<int,double> duration;
  size_t segment=0,previousId=0;
  long long previousDay=0;
  double bucketDuration=0;
  Acc bucket;long long key=0;bool occupied=false;double previous=missing();
  auto flush=[&]{if(!bucket.records)return;
    const double angle=std::atan2(bucket.sn,bucket.cs)*180/pi;
    const int w=idx(bucket.wind.y,windLow,windHigh,windStep),a=idx(angle,angleLow,angleHigh,angleStep);
    if(w>=0&&a>=0){auto& target=bins[{w,a}];target.wind.add(0,bucket.wind.y);target.power.add(angle,bucket.power.y);
      const int fine=int(std::floor((bucket.wind.y-windLow)/.1+1e-10));
      quality[{w,a,fine}].push_back(bucket.power.y);
      auto& strata=detailed[{w,a}];
      strata[0][fine].add(bucket.wind.y,bucket.power.y);
      strata[1+segment%2][fine].add(bucket.wind.y,bucket.power.y);
      const CellKey offset{w,idx(angle,angleLow-angleStep*.5,angleHigh,angleStep)};
      shifted[offset][fine].add(bucket.wind.y,bucket.power.y);
      shiftedAngles[offset].add(angle,bucket.power.y);
      segmentIds[w].insert(segment);duration[w]+=bucketDuration;
      if(angle>=zeroLow&&angle<=zeroHigh)reference[w][fine].add(bucket.wind.y,bucket.power.y);
      target.records+=bucket.records;target.days.insert(bucket.days.begin(),bucket.days.end());++r.timeBuckets;}
    bucket=Acc{};bucketDuration=0;};
  for(size_t i=0;i<samples.size();++i){if(i%4096==0)check(stop);const auto& s=samples[i];
    if(!std::isfinite(s.time)||!std::isfinite(s.wind)||!std::isfinite(s.power)||!std::isfinite(s.angle)||s.wind<r.low||s.wind>r.high){++r.outside;continue;}
    if(std::isfinite(previous)&&s.time<=previous){++r.duplicateTimes;continue;}
    if(!s.peakSettled)continue;
    const double dt=s.time-previous;
    const bool gap=std::isfinite(dt)&&std::isfinite(r.cadence)&&dt>3*r.cadence;
    const bool split=std::isfinite(previous)&&(gap||s.day!=previousDay||s.id.second!=previousId+1);
    if(gap)++r.gaps;
    const auto next=static_cast<long long>(std::floor(s.time/r.quantum+1e-7));
    if(occupied&&(next!=key||split))flush();
    if(split)++segment;
    if(!split&&std::isfinite(dt))bucketDuration+=dt;
    occupied=true;key=next;previous=s.time;previousDay=s.day;previousId=s.id.second;
    bucket.wind.add(0,s.wind);bucket.power.add(0,s.power);bucket.sn+=std::sin(s.angle*pi/180);bucket.cs+=std::cos(s.angle*pi/180);
    ++bucket.records;bucket.days.insert(s.day);++r.used;
  }flush();
  if(commonReference)reference=*commonReference;
  r.referenceWind=reference;
  std::map<int,Band> bands;std::map<int,std::set<long long>> dates;
  for(const auto& entry:bins){const int w=entry.first.first,a=entry.first.second;const auto& value=entry.second;
    auto& band=bands[w];band.index=w;band.low=std::max(r.low,windLow+w*windStep);band.high=std::min(r.high,windLow+(w+1)*windStep);
    band.samples+=value.records;band.blocks+=value.power.n;dates[w].insert(value.days.begin(),value.days.end());
    band.bins.push_back({a,value.power.x,value.power.y,value.wind.y,value.power.sd(),value.records,value.power.n});
  }
  std::map<CellKey,size_t> flagged;
  for(auto& row:quality){
    check(stop);auto& values=row.second;if(values.size()<8)continue;
    auto mid=values.begin()+values.size()/2;
    std::nth_element(values.begin(),mid,values.end());const double median=*mid;
    for(auto& value:values)value=std::abs(value-median);
    std::nth_element(values.begin(),mid,values.end());const double mad=*mid;
    if(mad>0)flagged[{std::get<0>(row.first),std::get<1>(row.first)}]+=
      std::count_if(values.begin(),values.end(),[&](double d){return d>4.5*1.4826*mad;});
  }
  size_t peaks=0;
  for(auto& entry:bands){check(stop);auto& band=entry.second;band.groups=dates[entry.first].size();const auto& ref=reference[entry.first];
    double sum=0,weight=0;for(const auto& cell:ref)if(cell.second.n>=3){sum+=cell.second.n*cell.second.y;weight+=cell.second.n;}
    if(weight)band.baseline=sum/weight;
    Band halves[2];for(auto& h:halves){h.low=band.low;h.high=band.high;}
    for(auto& bin:band.bins){
      bin.flagged=flagged[{entry.first,bin.index}];
      const auto& cells=detailed.at({entry.first,bin.index});
      standardize(bin,cells[0],ref,minimumPower);
      for(int i=0;i<2;++i){AngleBin part=bin;part.matched=part.relative=part.matchedWind=missing();
        standardize(part,cells[i+1],ref,minimumPower);halves[i].bins.push_back(part);}
    }
    band.coveredSeconds=duration[entry.first];band.segments=segmentIds[entry.first].size();
    Band offsetBand;
    for(auto it=shiftedAngles.lower_bound({entry.first,0});it!=shiftedAngles.end()&&it->first.first==entry.first;++it){
      AngleBin bin;bin.index=it->first.second;bin.angle=it->second.x;bin.power=it->second.y;bin.blocks=it->second.n;
      standardize(bin,shifted.at(it->first),ref,minimumPower);offsetBand.bins.push_back(bin);
    }
    fit(band,p,angleStep);
    if(band.valid){
      for(auto& h:halves)fit(h,p,angleStep);
      if(halves[0].valid&&halves[1].valid){
        band.timeCheck=std::max({std::abs(halves[0].peak-halves[1].peak),std::abs(band.peak-halves[0].peak),std::abs(band.peak-halves[1].peak)});
        band.repeated=band.timeCheck<=angleStep;
        band.reason=band.repeated?"不同运行片段峰位一致":"不同运行片段峰位不一致";
      }
      fit(offsetBand,p,angleStep);
      if(offsetBand.valid)band.shiftedPeak=offsetBand.peak;
      if(!offsetBand.valid||std::abs(band.shiftedPeak-band.peak)>angleStep){
        band.repeated=false;band.reason="半箱平移后峰位未复现";
      }else if(band.repeated)band.reason="分段复算与半箱平移均通过";
      band.cosinePeak=cosineCheck(band,angleStep);
      if(std::isfinite(band.cosinePeak)&&std::abs(band.cosinePeak-band.peak)>angleStep){
        band.repeated=false;band.reason="局部二次与余弦模型峰位不一致";}
    }
    peaks+=band.valid;r.bands.push_back(std::move(band));}
  r.outcome=r.bands.empty()?"筛选后无可绘制数据，请检查测点、时间与风速范围":peaks?"已显示分箱曲线及局部峰值参考":"已显示分箱趋势；当前数据暂不提供峰值参考";
  return r;
}
}

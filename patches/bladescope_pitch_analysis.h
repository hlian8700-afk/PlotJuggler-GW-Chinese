#pragma once
#include "bladescope_fit_math.h"
namespace BladePitch {
using namespace BladeFit;
struct Window {
 double start=0,end=0;Bin wind,power,speed,pitch;size_t n=0;
 double axisSpread=0,tracking=0,yaw=missing(),direction=missing(),delta=missing(),pitchDelta=missing(),speedDelta=missing();
 bool stable=false,feedback=false,performance=false;std::string reason;
};
struct Result {std::vector<Window> windows;size_t input=0,accepted=0,alignment=0,invalid=0,operating=0,shortWindows=0;std::vector<std::string> warnings;};
inline Result analyze(const Channels& ch,const Params& p,const Result* reference=nullptr,const std::atomic_bool* stop=nullptr){
 Result r;
 for(int role:{int(Wind),int(Power),int(Pitch)})if(ch[role].empty())throw std::runtime_error("M57需要风速、功率、至少一支桨距反馈和转速");
 int speed=ch[Rotor].empty()?Generator:Rotor;if(ch[speed].empty())throw std::runtime_error("请关联叶轮或发电机转速");
 for(const auto& series:ch)for(size_t i=0;i<series.size();++i)if(!std::isfinite(series[i].x)||(i&&series[i].x<series[i-1].x))throw std::runtime_error("测点时间须有限且非递减");
 if(!(p.rated>0&&p.ratedWind>p.cutIn&&p.cutOut>p.ratedWind))throw std::runtime_error("请确认当前机组额定功率及切入、额定、切出风速");
 if(p.filterState&&ch[Status].empty())throw std::runtime_error("状态筛选已开启，请关联运行状态");
 for(int role:{int(FaultFlag),int(CurtailFlag),int(TransitionFlag),int(Yaw),int(Direction),int(YawActiveFlag),int(Pitch2),int(Pitch3)})
  if(ch[role].empty())r.warnings.push_back(std::string("未关联：")+(
    role==FaultFlag?"故障":role==CurtailFlag?"限功率":role==TransitionFlag?"启停":role==Yaw?"对风角":role==Direction?"绝对风向":role==YawActiveFlag?"偏航活动":role==Pitch2?"2号桨距":"3号桨距"));
 r.warnings.push_back("60秒窗口筛查，短录波可查看原始证据；标志正常值按0处理，需核对机型；独立变桨时三轴差异仅展示");
 if(!reference)r.warnings.push_back("未选择健康参考：机械零位仅可查看运行线索，不能确认偏移");
 std::array<size_t,NRoles> cursor{};std::array<double,NRoles> cadence{};
 for(int role=0;role<NRoles;++role){
  std::vector<double> d;for(size_t i=1;i<ch[role].size()&&d.size()<4096;++i)if(ch[role][i].x>ch[role][i-1].x)d.push_back(ch[role][i].x-ch[role][i-1].x);
  if(!d.empty()){auto m=d.begin()+d.size()/2;std::nth_element(d.begin(),m,d.end());cadence[role]=*m;}
 }
 struct Acc {Window w;Bin yaw,direction;double maxGap=0;size_t axes=0,commands=0;};
 std::map<long long,Acc> buckets;double previous=missing();
 for(size_t i=0;i<ch[Wind].size();++i){
  if(i%4096==0&&stop&&stop->load())throw std::runtime_error("计算已取消");
  ++r.input;double t=ch[Wind][i].x;
  if(t<p.start||t>p.end||!passesWorkspaceFilters(p,t)){++r.operating;continue;}
  auto read=[&](int role){
   const auto& series=ch[role];if(series.empty()||t<series.front().x||t>series.back().x)return missing();
   double v=match(series,cursor[role],t,p.tolerance,role>=Status&&role<=YawActiveFlag);
   size_t n=cursor[role];
   if(n&&n<series.size()&&series[n].x!=t&&cadence[role]>0&&series[n].x-series[n-1].x>3*cadence[role])return missing();
   return v;
  };
  double wind=ch[Wind][i].y,power=read(Power),rpm=read(speed),pitch=read(Pitch);
  if(!std::isfinite(wind)||!std::isfinite(power)||!std::isfinite(rpm)||!std::isfinite(pitch)){++r.alignment;continue;}
  if(wind<p.cutIn||wind>p.cutOut||power<=0||power>p.rated*1.15||rpm<=0){++r.invalid;continue;}
  bool bad=false;
  if(p.filterState)bad=read(Status)!=p.normal;
  if(p.rejectFlags)for(int role:{int(FaultFlag),int(CurtailFlag),int(TransitionFlag),int(YawActiveFlag)})if(!ch[role].empty())bad|=read(role)!=0;
  double yaw=read(Yaw);if(std::isfinite(yaw)){yaw=std::fmod(yaw+540,360)-180;bad|=std::abs(yaw)>10;}
  for(const auto& limit:p.limits){double v=read(limit.first);bad|=!std::isfinite(v)||v<limit.second.first||v>limit.second.second;}
  double limit=read(PowerLimitKW);if(std::isfinite(limit)&&limit<.95*p.rated&&std::abs(power-limit)<.02*p.rated)bad=true;
  if(bad){++r.operating;continue;}
  auto& a=buckets[(long long)std::floor(t/60)];auto& w=a.w;
  if(!w.n)w.start=t;else a.maxGap=std::max(a.maxGap,t-w.end);
  w.end=t;++w.n;++r.accepted;w.wind.add(0,wind);w.power.add(0,power);w.speed.add(0,rpm);w.pitch.add(0,pitch);
  if(std::isfinite(yaw))a.yaw.add(0,yaw);
  double direction=read(Direction);if(std::isfinite(direction)){direction=std::fmod(direction+720,360);a.direction.add(std::sin(direction*pi/180),std::cos(direction*pi/180));}
  double b2=read(Pitch2),b3=read(Pitch3);
  if(std::isfinite(b2)&&std::isfinite(b3)){w.axisSpread+=std::max({pitch,b2,b3})-std::min({pitch,b2,b3});++a.axes;}
  double tracking=0;bool all=true;
  for(auto pair:std::array<std::pair<int,int>,3>{{{Pitch,PitchCommand1},{Pitch2,PitchCommand2},{Pitch3,PitchCommand3}}}){
   double actual=read(pair.first),cmd=read(pair.second);all&=std::isfinite(actual)&&std::isfinite(cmd);
   if(std::isfinite(actual)&&std::isfinite(cmd))tracking=std::max(tracking,std::abs(actual-cmd));
  }
  if(all){w.tracking+=tracking;++a.commands;}
 }
 for(auto& entry:buckets){
  auto& a=entry.second;auto& w=a.w;w.axisSpread=a.axes?w.axisSpread/a.axes:missing();w.tracking=a.commands?w.tracking/a.commands:missing();
  w.yaw=a.yaw.n?a.yaw.y:missing();w.direction=a.direction.n?std::fmod(std::atan2(a.direction.x,a.direction.y)*180/pi+360,360):missing();
  w.stable=w.n>=5&&w.end-w.start>=30&&a.maxGap<=15&&w.wind.sd()<=.5&&w.pitch.sd()<=1&&w.power.sd()/p.rated<=.05&&w.speed.sd()/w.speed.y<=.05;
  if(!w.stable){++r.shortWindows;w.reason="数据不足：片段过短或存在明显动态变化";}
  else{
   w.feedback=std::isfinite(w.tracking)&&w.tracking>.5;
   w.reason=w.feedback?"反馈跟随异常线索：三轴最大平均跟随差超过0.5°，核查执行机构和反馈":"数据不足：机械零位需要健康参考或独立测量";
   if(reference){
    Bin bp,bs,bb;size_t groups=0;
    for(const auto& base:reference->windows){
     if(!base.stable||std::floor(base.wind.y/.1)!=std::floor(w.wind.y/.1))continue;
     if(std::isfinite(base.direction)!=std::isfinite(w.direction))continue;
     if(std::isfinite(w.direction)&&int(base.direction/45)!=int(w.direction/45))continue;
     if((base.wind.y>=p.ratedWind)!=(w.wind.y>=p.ratedWind))continue;
     if(std::isfinite(base.yaw)&&std::isfinite(w.yaw)&&std::abs(base.yaw-w.yaw)>3)continue;
     bp.add(0,base.power.y);bs.add(0,base.speed.y);bb.add(0,base.pitch.y);++groups;
    }
    if(groups>=3){
     w.delta=w.power.y-bp.y;w.speedDelta=100*(w.speed.y/bs.y-1);w.pitchDelta=w.pitch.y-bb.y;
     w.performance=w.delta< -std::max(.03*p.rated,2*bp.sd());
     bool pitchEvidence=std::abs(w.pitchDelta)>std::max(.5,2*bb.sd());
     w.reason=w.performance&&pitchEvidence?"多项偏离：功率与桨距共同偏离参考，需跨时段及现场复核":w.performance?"性能偏离：需排查测风、尾流、叶片表面和控制工况":"未见持续性能偏离：仅限当前覆盖工况";
     if(w.feedback)w.reason+="；存在反馈跟随异常";
    }else w.reason="数据不足：同风速、方向、控制区间的健康参考不足3个有效片段";
   }
  }
  r.windows.push_back(w);
 }
 return r;
}
}

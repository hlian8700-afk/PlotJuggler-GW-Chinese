#pragma once
#include "bladescope_fit_math.h"
#include <QStringList>
#include <QVariantMap>
#include <QRegularExpression>
#include <QJsonObject>
#include <QJsonArray>
namespace BladeAuto {
using namespace BladeFit;
inline QString norm(QString value){static const QRegularExpression expression("[^a-z0-9\\p{Han}]");return value.toLower().remove(expression);}
inline QStringList labels(int role){
 static const QStringList names[]={
  {"风速","机舱风速","风速实时值","windspeed","grWindSpeed","WTUR.WSpd.Ra.F32"},
  {"有功功率","变流器有功功率","电网有功功率","activepower","grGridActivePower","WCNV.PwrAt.Ra.F32","WTUR.PwrAt.Ra.F32"},
  {"叶轮转速","叶轮转速瞬时值","rotorspeed","grRotorSpeed1","WROT.Spd.Ra.F32.Rotor"},
  {"发电机转速","发电机转速瞬时值","generatorspeed","grGeneratorSpeed","WGEN.Spd.Ra.F32"},
  {"桨距角","1号桨距角","1号变桨桨距角","pitchanglea","pitchangle1","grPitchAngleA","WTPS.Ang.Ra.F32.blade1"},
  {"绝对风向","绝对风向角","环境风向","absolutewinddirection","WTUR.Wdir.Ra.F32.abs"},
  {"对风角度","偏航误差","偏航系统对风角度","yawmisalignment","yawerror","WYAW.Wdir.Ra.F32"},
  {"发电机转矩","转矩","发电机转矩百分比","generatortorque","WCNV.Other.Ra.F32.Torque"},
  {"运行状态码","整机运行状态码","机组运行模式","operatingstate","WTUR.State.Rn.I8"},
  {"室外温度","环境温度","ambienttemperature","WTUR.Temp.Ra.F32"},
  {"故障标志","主故障","主故障文本","faultflag","WTUR.Flt.Rs.S.main"},
  {"限功率标志","限功率状态码","curtailmentflag","WTUR.Other.Rn.I16.LimPow"},
  {"启停过渡标志","transitionflag"},
  {"偏航活动标志","偏航动作反馈","yawactive","WTUR.Bool.Rd.b0.yawAct"},
  {"机舱方位角","机舱位置角","nacelleheading","nacelleposition"},
  {"有功限值指令","有功功率限值","功率限值指令","activepowerlimit"},
  {"2号桨距角","2号变桨桨距角","pitchangleb","pitchangle2","grPitchAngleB","WTPS.Ang.Ra.F32.blade2"},
  {"3号桨距角","3号变桨桨距角","pitchanglec","pitchangle3","grPitchAngleC","WTPS.Ang.Ra.F32.blade3"},
  {"1号桨距指令","1号变桨角度指令","pitchcommand1","pitchsetpointa"},
  {"2号桨距指令","2号变桨角度指令","pitchcommand2","pitchsetpointb"},
  {"3号桨距指令","3号变桨角度指令","pitchcommand3","pitchsetpointc"}};
 return role>=0&&role<NRoles?names[role]:QStringList{};
}
struct Signal {QString key,raw,cn,unit,kind;bool valid=false;};
struct Candidate {QString key,reason;int score=0;bool ambiguous=false;};
inline Candidate score(int role,const Signal& s){
 Candidate out{s.key,{},0,false};if(!s.valid)return out;
 if(s.kind=="event"||s.kind=="action"||s.kind=="snapshot"||s.kind=="counter")return out;
 QStringList tokens{s.key,s.raw,s.cn};const QString raw=norm(s.raw),text=norm(s.cn+s.raw);
 bool command=text.contains("指令")||text.contains("command")||text.contains("setpoint");
 if((role==Power||role==TorquePct||role==Pitch||role==Pitch2||role==Pitch3)&&command)return out;
 if(role==Yaw&&(text.contains("绝对")||raw.contains("abs")||text.contains("nacelleposition")))return out;
 if(role==Direction&&((text.contains("对风")&&!text.contains("绝对风"))||raw=="wyawwdirraf32"))return out;
 if(role==Power&&(text.contains("无功")||text.contains("reactive")||text.contains("限值")))return out;
 if(role==Rotor&&text.contains("发电机"))return out;
 if(role==Generator&&text.contains("叶轮"))return out;
 if(role==Temp&&(text.contains("绕组")||text.contains("轴承")||text.contains("柜内")))return out;
 for(auto token:tokens){
  token=norm(token);
  for(auto name:labels(role)){
   name=norm(name);if(token.isEmpty())continue;
   if(token==name){out.score=100;out.reason="原始标签或中文名称准确匹配";break;}
   if(token.startsWith(name)&&token.mid(name.size()).contains(QRegularExpression("^(rpm|ms|kw|deg|度|瞬时值|反馈|百分比|nm|knm|c)+$"))&&out.score<95){out.score=95;out.reason="名称及单位匹配";}
   else if(name.size()>=5&&token.contains(name)&&out.score<65){out.score=65;out.reason="关键词候选，需核对含义";}
  }
 }
 if(out.score){
  const auto unit=norm(s.unit);
  bool mismatch=(role==Power||role==PowerLimitKW)?(!unit.isEmpty()&&unit!="kw"):
    (role==Rotor||role==Generator)?(!unit.isEmpty()&&unit!="rpm"):
    (role==Pitch||role==Pitch2||role==Pitch3||role==Direction||role==Yaw||role==NacelleHeading||role>=PitchCommand1)?(!unit.isEmpty()&&unit!="deg"&&unit!="度"&&unit!="°"):false;
  if(mismatch){out.ambiguous=true;out.reason+="；单位需核对";}
  if(role==TorquePct){out.ambiguous=true;out.reason+="；请核对转矩输入单位";}
  if(s.kind=="statistic"){out.ambiguous=true;out.reason+="；统计量，需确认输入类型";}
 }
 return out;
}
inline std::vector<Candidate> candidates(int role,const std::vector<Signal>& inputSignals){
 std::vector<Candidate> result;
 for(const auto& s:inputSignals){auto c=score(role,s);if(c.score)result.push_back(c);}
 std::sort(result.begin(),result.end(),[](const Candidate& a,const Candidate& b){return a.score==b.score?a.key<b.key:a.score>b.score;});
 if(result.size()>1)for(auto& c:result)c.ambiguous=true;
 return result;
}
struct Suggestion{QString key;double value;QString reason;bool explicitValue=false;};
inline std::vector<Suggestion> parameters(const QJsonObject& curve){
 std::vector<Suggestion> result;const auto model=curve["model"].toString();const auto points=curve["points"].toArray();
 auto add=[&](QString k,double v,QString why,bool direct=false){if(std::isfinite(v)&&v>0)result.push_back({k,v,why,direct});};
 double rated=curve["rated_kw"].toDouble();
 if(rated>0)add("rated",rated,"曲线元信息额定功率 kW",true);
 else{
  auto mw=QRegularExpression("([0-9]+(?:[.][0-9]+)?)\\s*MW",QRegularExpression::CaseInsensitiveOption).match(model);
  auto gw=QRegularExpression("(?:GWH?|GW)[0-9]+[-/]([0-9]+(?:[.][0-9]+)?)",QRegularExpression::CaseInsensitiveOption).match(model);
  if(mw.hasMatch())rated=mw.captured(1).toDouble()*1000;
  else if(gw.hasMatch()){rated=gw.captured(1).toDouble();if(rated<100)rated*=1000;}
  if(rated>0)add("rated",rated,"根据机型名称推断，需核对运行模式");
 }
 if(curve["diameter_m"].toDouble()>0)add("diameter",curve["diameter_m"].toDouble(),"曲线元信息叶轮直径 m",true);
 else{
  auto d=QRegularExpression("(?:GWH?|EN|MySE|SI|WD|XE|D)([0-9]{2,3})(?:[-/]|$)",QRegularExpression::CaseInsensitiveOption).match(model);
  if(d.hasMatch())add("diameter",d.captured(1).toDouble(),"根据机型命名推断直径，需确认叶轮配置");
 }
 for(auto item:std::vector<std::pair<QString,QString>>{{"rho","density"},{"cutIn","cut_in"},{"ratedWind","rated_wind"},{"cutOut","cut_out"}})
  if(curve[item.second].toDouble()>0)add(item.first,curve[item.second].toDouble(),"曲线明确元信息，需确认适用工况",true);
 if(points.size()>=2){
  if(!curve.contains("cut_in"))for(int i=1;i<points.size();++i)
   if(points[i-1].toArray()[1].toDouble()==0&&points[i].toArray()[1].toDouble()>0){
    add("cutIn",points[i].toArray()[0].toDouble(),"首次零功率到正功率采样区间，分辨率受风速步长限制");break;}
  if(rated>0&&!curve.contains("rated_wind"))for(int i=0;i+2<points.size();++i){
   bool flat=true;for(int j=i;j<=i+2;++j)flat&=std::abs(points[j].toArray()[1].toDouble()-rated)<=.01*rated;
   if(flat){add("ratedWind",points[i].toArray()[0].toDouble(),"连续3点接近额定功率的平台起点，需核对厂家定义");break;}
  }
 }
 return result;
}
}

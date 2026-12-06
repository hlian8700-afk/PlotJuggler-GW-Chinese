#include "bladescope_pitch_analysis.h"
#include <cassert>
#include <iostream>
using namespace BladeFit;
Channels fixture(double power,double beta){
 Channels c;
 for(int i=0;i<360;++i){double t=i;
  for(auto role:{Wind,Power,Pitch,Rotor,Pitch2,Pitch3,PitchCommand1,PitchCommand2,PitchCommand3,Direction,Yaw}){
   double v=role==Wind?7.05:role==Power?power:role==Rotor?10:role==Direction?90:role==Yaw?0:beta;
   c[role].push_back({t,v});
  }
 }return c;
}
int main(){
 Params p;p.rated=6000;p.ratedWind=12;p.tolerance=0;
 auto healthy=BladePitch::analyze(fixture(3000,0),p);
 assert(healthy.windows.size()==6&&healthy.windows[0].stable&&!healthy.windows[0].feedback);
 auto same=BladePitch::analyze(fixture(3000,0),p,&healthy);assert(std::abs(same.windows[0].delta)<1e-10);
 auto offset=BladePitch::analyze(fixture(2600,1),p,&healthy);assert(offset.windows[0].performance&&offset.windows[0].pitchDelta==1);
 auto low=fixture(2600,0);auto uncertain=BladePitch::analyze(low,p);assert(uncertain.windows[0].reason.find("数据不足")!=std::string::npos);
 auto follow=fixture(3000,1);for(auto& pt:follow[PitchCommand2])pt.y=0;
 assert(BladePitch::analyze(follow,p).windows[0].feedback);
 auto gap=fixture(3000,0);for(size_t i=10;i<gap[Power].size();++i)gap[Power][i].x+=1000;
 assert(BladePitch::analyze(gap,p).accepted==10);
 auto limited=fixture(3000,0);limited[CurtailFlag]=limited[Wind];for(auto& pt:limited[CurtailFlag])pt.y=1;
 assert(BladePitch::analyze(limited,p).accepted==0);
 auto changed=fixture(3000,0);for(auto& pt:changed[Wind])pt.y=8;
 assert(!std::isfinite(BladePitch::analyze(changed,p,&healthy).windows[0].delta));
 std::atomic_bool stop{true};bool canceled=false;try{BladePitch::analyze(low,p,nullptr,&stop);}catch(...){canceled=true;}assert(canceled);
 std::cout<<"M57 health baseline, hidden-zero uncertainty, tracking, gaps, curtailment, matching and cancellation passed\n";
}

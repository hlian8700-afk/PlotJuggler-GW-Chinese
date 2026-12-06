#include "bladescope_yaw_ui.h"
#include <QApplication>
#include <cassert>
#include <iostream>
int main(int argc,char** argv){QApplication app(argc,argv);BladeFit::Params machine;machine.cutIn=4;machine.cutOut=22;
  BladeYawUI::Settings widget({},nullptr,true,machine);auto values=widget.values();auto c=BladeYawUI::config(values);
  assert(c.simpleMode&&c.windLow==4&&c.windHigh==22&&c.angleStep==2);
  assert(widget.findChildren<QDoubleSpinBox*>().size()==10&&!widget.findChild<QCheckBox*>("m56_peakMachineConfirmed"));
  auto* width=widget.findChild<QDoubleSpinBox*>("m56_angleStep");width->setValue(4);
  BladeYawUI::Settings restored(widget.values(),nullptr,true,machine);assert(BladeYawUI::config(restored.values()).angleStep==4);
  BladeYawUI::Settings legacy({});assert(legacy.findChild<QDoubleSpinBox*>("m56_positiveLow")&&!legacy.findChild<QDoubleSpinBox*>("m56_peak_minGroups"));
  std::cout<<"M56 settings: four simple controls, machine defaults, template round trip, legacy pair settings preserved\n";
}

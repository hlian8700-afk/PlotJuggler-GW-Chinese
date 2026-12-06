#include "bladescope_yaw_ui.h"
#include <QApplication>
#include <cassert>
#include <iostream>
int main(int argc,char** argv){QApplication app(argc,argv);
  BladeYawUI::Settings widget({});auto initial=widget.values();auto c=BladeYawUI::config(initial);
  assert(!c.peak.machineConfirmed&&c.peak.blockSeconds==60&&c.peak.minGroups==3);
  auto* block=widget.findChild<QDoubleSpinBox*>("m56_peak_blockSeconds");
  auto* confirmed=widget.findChild<QCheckBox*>("m56_peakMachineConfirmed");
  assert(block&&confirmed);block->setValue(120);confirmed->setChecked(true);
  BladeYawUI::Settings restored(widget.values());auto next=BladeYawUI::config(restored.values());
  assert(next.peak.machineConfirmed&&next.peak.blockSeconds==120);BladeYawPeak::validate(next.peak);
  next.peak.maxPowerFraction=next.peak.minPowerFraction;bool bad=false;try{BladeYawPeak::validate(next.peak);}catch(...){bad=true;}assert(bad);
  std::cout<<"M56 settings defaults, widget presence, template round-trip and validation passed\n";
}

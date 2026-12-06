#pragma once
#include "bladescope_yaw_analysis.h"
#include <QJsonObject>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QScrollArea>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QSplitter>
#include <QPushButton>
#include <QGroupBox>

namespace BladeYawUI
{
using BladeYaw::Config;
inline Config config(const QJsonObject& o)
{
  Config c;
  auto n=[&](const char* key,double initial){return o.value(key).toDouble(initial);};
  c.windLow=n("windLow",6);c.windHigh=n("windHigh",9);c.windStep=n("windStep",1);
  c.angleLow=n("angleLow",-20);c.angleHigh=n("angleHigh",20);c.angleStep=n("angleStep",1);
  c.baselineLow=n("baselineLow",-2);c.baselineHigh=n("baselineHigh",2);c.minBaselinePower=n("minBaselinePower",100);
  c.positiveLow=n("positiveLow",4);c.positiveHigh=n("positiveHigh",8);c.negativeLow=n("negativeLow",-8);c.negativeHigh=n("negativeHigh",-4);c.pairStep=n("pairStep",1);
  c.physicalWindHigh=n("physicalWindHigh",60);c.physicalPowerLow=n("physicalPowerLow",0);c.physicalPowerHigh=n("physicalPowerHigh",20000);
  c.deadband=n("deadband",1);c.minCoverage=n("minCoverage",.5);c.mixedFraction=n("mixedFraction",.3);
  c.minSamples=int(n("minSamples",20));c.baselineMode=int(n("baselineMode",0));
  c.mirror=o.value("mirror").toBool(true);c.poolDates=o.value("poolDates").toBool();c.groupDates=o.value("groupDates").toBool(true);c.rejectYaw=o.value("rejectYaw").toBool();
  c.sectorStart=n("sectorStart",0);c.sectorEnd=n("sectorEnd",360);
  c.pitchFilter=o.value("pitchFilter").toBool(false);c.pitchLow=n("pitchLow",-1);c.pitchHigh=n("pitchHigh",0);
  c.steady=o.value("steady").toBool(false);
  c.simpleMode=o.value("simpleBins").toBool(false);
  return c;
}
class Settings : public QWidget
{
  QMap<QString,QDoubleSpinBox*> numbers;
  QMap<QString,QCheckBox*> checks;
  QComboBox* baseline=nullptr;
  QJsonObject original;bool simpleMode=false;
  QLabel* preview;
public:
  explicit Settings(const QJsonObject& values,QWidget* parent=nullptr,bool simple=false,const BladeFit::Params& machine=BladeFit::Params{}):QWidget(parent)
  {
    original=values;simpleMode=simple;
    auto* layout=new QVBoxLayout(this);auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);layout->addWidget(scroll);
    auto* body=new QWidget;auto* form=new QFormLayout(body);scroll->setWidget(body);
    auto number=[&](QString key,QString label,double initial,double low,double high,int decimals=2){
      auto* control=new QDoubleSpinBox;control->setRange(low,high);control->setDecimals(decimals);control->setValue(values.value(key).toDouble(initial));
      control->setObjectName("m56_"+key);numbers[key]=control;form->addRow(label,control);
    };
    auto check=[&](QString key,QString label,bool initial){auto* control=new QCheckBox(label);
      control->setChecked(values.value(key).toBool(initial));control->setObjectName("m56_"+key);checks[key]=control;form->addRow(control);};
    auto* pitchOptions=new QGroupBox("桨距角范围筛选（指定控制工况）");
    pitchOptions->setCheckable(true);pitchOptions->setChecked(values.value("pitchFilter").toBool(false));
    auto* pitchLayout=new QFormLayout(pitchOptions);
    for(const auto& item:QList<QPair<QString,double>>{{"pitchLow",-1},{"pitchHigh",0}}){
      auto* spin=new QDoubleSpinBox;spin->setRange(-180,180);spin->setDecimals(2);
      spin->setValue(values.value(item.first).toDouble(item.second));spin->setObjectName("m56_"+item.first);
      numbers[item.first]=spin;pitchLayout->addRow(item.first=="pitchLow"?"有效下限 (°)":"有效上限 (°)",spin);
    }
    auto* presets=new QWidget;auto* buttons=new QHBoxLayout(presets);
    for(int k=0;k<2;++k){auto* b=new QPushButton(k?"0°附近":"−0.5°附近");buttons->addWidget(b);
      connect(b,&QPushButton::clicked,this,[this,k]{numbers["pitchLow"]->setValue(k?-.5:-1);numbers["pitchHigh"]->setValue(k?.5:0);});}
    pitchLayout->addRow(presets);form->addRow(pitchOptions);
    connect(pitchOptions,&QGroupBox::toggled,this,[this](bool enabled){original["pitchFilter"]=enabled;});
    if(simple){
      auto interval=[&](QString low,QString high,QString label,double lo,double hi,double minimum,double maximum){
        auto* row=new QWidget;auto* line=new QHBoxLayout(row);line->setContentsMargins(0,0,0,0);
        for(const auto& item:QList<QPair<QString,double>>{{low,lo},{high,hi}}){auto* control=new QDoubleSpinBox;
          control->setDecimals(2);control->setRange(minimum,maximum);control->setValue(item.second);control->setObjectName("m56_"+item.first);
          numbers[item.first]=control;line->addWidget(control);if(item.first==low)line->addWidget(new QLabel("～"));}
        form->addRow(label,row);
      };
      const double machineLo=machine.cutIn>=0?machine.cutIn:1;
      const double machineHi=machine.cutOut>machineLo?machine.cutOut:25;
      double low=std::max(machineLo,values.value("windLow").toDouble(machineLo));
      double high=std::min(machineHi,values.value("windHigh").toDouble(machineHi));
      if(high<=low){low=machineLo;high=machineHi;}
      interval("windLow","windHigh","分析风速范围 (m/s)",low,high,0,100);
      number("windStep","风速分组宽度 (m/s)",1,.1,20);
      interval("angleLow","angleHigh","对风角度范围 (°)",values.value("angleLow").toDouble(-20),values.value("angleHigh").toDouble(20),-180,179.99);
      number("angleStep","角度分组宽度 (°)",2,.1,180);
      if(!values.value("simpleBins").toBool())numbers["angleStep"]->setValue(2);
      number("sectorStart","自定义来流风向起点（°，顺时针）",0,0,360);
      number("sectorEnd","自定义来流风向终点（°，可跨0°）",360,0,360);
      check("rejectYaw","排除偏航活动（需关联标志）",false);
      check("steady","自动识别稳态片段（60秒窗口）",false);
      auto* hint=new QLabel(QString("当前机组：切入 %1、额定 %2、切出 %3 m/s；请在“机组与计算”核对。\n先绘制有效分箱曲线；浅色点表示样本较少，缺箱断线。拟合仅在峰值两侧数据足够时显示，不要求60秒稳定块或多个日期。候选角度不是控制补偿量。").arg(machine.cutIn).arg(machine.ratedWind>0?QString::number(machine.ratedWind):QString("未设置")).arg(machine.cutOut));
      hint->setWordWrap(true);form->addRow(hint);return;
    }
    number("windLow","风速下限 (m/s)",6,.01,60);number("windHigh","风速上限 (m/s)",9,.01,60);number("windStep","风速箱宽 (m/s)",1,.01,20);
    number("angleLow","角度下限 (°)",-20,-180,179.99);number("angleHigh","角度上限 (°)",20,-180,179.99);number("angleStep","角度箱宽 (°)",1,.01,180);
    number("minSamples","每箱最低样本数",20,1,1000000,0);
    check("groupDates","按录波显示日期配对（关闭则按整个时间窗口）",true);
    check("rejectYaw","排除偏航活动（须在测点关联中配置，0 为静止）",false);
    baseline=new QComboBox;baseline->addItems({"零附近实测基线","导入标准功率曲线"});baseline->setCurrentIndex(values.value("baselineMode").toInt());form->addRow("基线来源",baseline);
    number("baselineLow","基线角度下限 (°)",-2,-180,179.99);number("baselineHigh","基线角度上限 (°)",2,-180,179.99);
    number("minBaselinePower","百分比基线功率须高于 (kW)",100,0,100000);
    check("poolDates","允许跨日期合并实测基线",false);
    check("mirror","镜像配对（自动计算负侧区间）",true);
    number("positiveLow","正侧近零端 (°)",4,0,179.99);number("positiveHigh","正侧远零端 (°)",8,0,179.99);
    number("negativeLow","负侧远零端 (°)",-8,-180,0);number("negativeHigh","负侧近零端 (°)",-4,-180,0);
    number("pairStep","配对细分宽度 (°)",1,.01,180);
    preview=new QLabel;preview->setWordWrap(true);preview->setObjectName("m56PairPreview");form->addRow(preview);
    number("physicalWindHigh","物理风速上限 (m/s)",60,.01,200);
    number("physicalPowerLow","物理功率下限 (kW)",0,-100000,100000);
    number("physicalPowerHigh","物理功率上限 (kW)",20000,-100000,100000);
    number("deadband","功率差死区 (kW)",1,0,100000);
    number("minCoverage","最低配对覆盖率 (0–1)",.5,0,1);
    number("mixedFraction","正负方向分歧比例 (0–0.5)",.3,.01,.5);
    auto* note=new QLabel("共用外部时间范围、运行状态和故障筛选。配对由近零端向远零端排列；零角度只参与残差。\n日期按当前录波显示时区划分。连续样本点数不代表独立证据数量。峰值曲线使用独立的四项简化设置；未关联偏航／限功率信号时无法完整排除相应工况。");note->setWordWrap(true);form->addRow(note);
    for(auto* control:numbers)connect(control,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this]{updatePreview();});
    connect(checks["mirror"],&QCheckBox::toggled,this,[this]{updatePreview();});updatePreview();
  }
  QJsonObject values() const
  {
    QJsonObject o=original;for(auto i=numbers.cbegin();i!=numbers.cend();++i)o[i.key()]=i.value()->value();
    for(auto i=checks.cbegin();i!=checks.cend();++i)o[i.key()]=i.value()->isChecked();
    if(baseline)o["baselineMode"]=baseline->currentIndex();o["simpleBins"]=simpleMode;return o;
  }
  void updatePreview()
  {
    const auto c=config(values());const auto neg=BladeYaw::negativeRange(c);
    numbers["negativeLow"]->setEnabled(!c.mirror);numbers["negativeHigh"]->setEnabled(!c.mirror);
    if(c.mirror){QSignalBlocker a(numbers["negativeLow"]),b(numbers["negativeHigh"]);numbers["negativeLow"]->setValue(neg.first);numbers["negativeHigh"]->setValue(neg.second);}
    try{
      BladeYaw::binCount(c.positiveLow,c.positiveHigh,c.pairStep,true);
      BladeYaw::binCount(neg.first,neg.second,c.pairStep,true);
      if(c.positiveLow<0||neg.second>0||std::abs(c.positiveHigh-c.positiveLow-(neg.second-neg.first))>1e-6)
        throw std::runtime_error("正负区间须方向正确且等宽");
      preview->setText(QString("首组 +%1～+%2 ↔ %3～%4°；末组包含最远端点。%5")
        .arg(c.positiveLow).arg(c.positiveLow+c.pairStep).arg(neg.second-c.pairStep).arg(neg.second)
        .arg(c.mirror?"镜像配对":"非对称区间比较"));
    }catch(const std::exception& e){preview->setText(QString("请调整范围或步长：%1").arg(QString::fromUtf8(e.what())));}
  }
};
inline QString date(long long key){return key?QString::number(key):QStringLiteral("整个时间窗口");}
inline QString range(double lo,double hi){return QString("%1～%2").arg(lo).arg(hi);}
inline QString windRange(const Config& c,int i){return range(c.windLow+i*c.windStep,std::min(c.windHigh,c.windLow+(i+1)*c.windStep));}
inline QStringList pairRange(const Config& c,int i)
{
  auto negative=BladeYaw::negativeRange(c);
  return {range(c.positiveLow+i*c.pairStep,c.positiveLow+(i+1)*c.pairStep),
          range(negative.second-(i+1)*c.pairStep,negative.second-i*c.pairStep)};
}
}


#pragma once
#include <QtWidgets>
#include "bladescope_buffersave.h"
namespace BladeTxtRecording {
inline bool confirmBufferTiming(QWidget* parent,const QString& path,const BladeBufferSave::Header& header,BladeBufferSave::Timing& timing)
{
  QDialog dialog(parent);dialog.setObjectName("bufferTimingDialog");dialog.setWindowTitle("金风 buffersave：确认时间定义");dialog.resize(650,440);auto* root=new QVBoxLayout(&dialog);
  auto* explanation=new QLabel("检测到分号分隔的金风 buffersave。Time 是相对零点的数值，可能含负值，不能直接当作 Unix 时间。文件未提供可确认的采样周期，请按控制器设置核对。");explanation->setWordWrap(true);root->addWidget(explanation);auto* form=new QFormLayout;root->addLayout(form);
  QComboBox unit;unit.setObjectName("bufferTimeUnit");unit.addItems({"采样序号 × 采样周期","相对毫秒","相对秒"});form->addRow("Time 的实际含义",&unit);
  QDoubleSpinBox period;period.setObjectName("bufferPeriodMs");period.setDecimals(6);period.setRange(.000001,3600000);period.setValue(10);period.setSuffix(" ms");period.setToolTip("10 ms 只是初始填写值，必须核对。序号模式用于换算；秒/毫秒模式仅用于检查缺测间隔。");form->addRow("采样周期（必须核对）",&period);
  const auto suggested=BladeBufferSave::suggestedZero(path,header);QDateTimeEdit zero(suggested.isValid()?suggested:QDateTime(QDate(2000,1,1),QTime(0,0),Qt::UTC));zero.setTimeSpec(Qt::UTC);zero.setDisplayFormat("yyyy-MM-dd HH:mm:ss.zzz");zero.setObjectName("bufferZeroTime");form->addRow("Time=0 对应的源时间",&zero);
  QComboBox zone;zone.addItems({"源时间 UTC+08:00","源时间 UTC"});form->addRow("源时间时区",&zone);
  auto* hint=new QLabel(suggested.isValid()?"零点为文件名日期 + ActiveTime 的建议值（假定年份为 20xx），未证明其代表 Time=0；请核对并可修改。":"没有可靠零点建议，请手动填写 Time=0 对应的日期时间。");hint->setWordWrap(true);root->addWidget(hint);
  QLabel result;result.setWordWrap(true);root->addWidget(&result);QCheckBox confirmed("我已核对时间单位、采样周期、Time=0 的时间与时区");confirmed.setObjectName("bufferTimeConfirmed");root->addWidget(&confirmed);
  QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);root->addWidget(&buttons);buttons.button(QDialogButtonBox::Ok)->setEnabled(false);
  auto update=[&]{confirmed.setChecked(false);const auto utc=zero.dateTime().toMSecsSinceEpoch()-(zone.currentIndex()==0?28800000LL:0LL);const double scale=unit.currentIndex()==0?period.value()/1000.:unit.currentIndex()==1?.001:1.;result.setText(QString("换算：UTC 时间 = 零点 UTC + Time × %1 秒；零点 UTC：%2。\n下一步请选择 Time 为时间列；通用秒/毫秒选项不会替代本页设置，起止筛选作用于换算后的 UTC 时间。").arg(scale,0,'g',12).arg(QDateTime::fromMSecsSinceEpoch(utc,Qt::UTC).toString("yyyy-MM-dd HH:mm:ss.zzz")));};
  QObject::connect(&unit,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[&]{update();});QObject::connect(&zone,qOverload<int>(&QComboBox::currentIndexChanged),&dialog,[&]{update();});QObject::connect(&period,qOverload<double>(&QDoubleSpinBox::valueChanged),&dialog,[&]{update();});QObject::connect(&zero,&QDateTimeEdit::dateTimeChanged,&dialog,[&]{update();});QObject::connect(&confirmed,&QCheckBox::toggled,buttons.button(QDialogButtonBox::Ok),&QPushButton::setEnabled);QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);update();
  if(dialog.exec()!=QDialog::Accepted||!confirmed.isChecked())return false;timing.unit=static_cast<BladeBufferSave::Timing::Unit>(unit.currentIndex());timing.periodMs=period.value();timing.zeroUtc=zero.dateTime().toMSecsSinceEpoch()/1000.-(zone.currentIndex()==0?28800.:0.);timing.confirmed=true;return true;
}

}

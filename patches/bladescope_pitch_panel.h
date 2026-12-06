#pragma once
#include "bladescope_pitch_analysis.h"
#include "bladescope_trend.h"
#include <QTableWidget>
#include <QHeaderView>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QFileDialog>
#include <QSaveFile>
#include <QMessageBox>
#include <QInputDialog>
#include <QVBoxLayout>
#include "qwt_plot.h"
#include "qwt_plot_curve.h"
#include "qwt_legend.h"
namespace BladePitchUI {
class Panel:public QWidget{
 std::shared_ptr<const BladeFit::Channels> data;
 BladeFit::Params params,referenceParams;
 std::shared_ptr<BladePitch::Result> result,reference;
 std::shared_ptr<std::atomic_bool> cancel;
 QTableWidget* table;QLabel* status;QwtPlot* plot;QComboBox* signal;
 std::vector<QwtPlotCurve*> curves;
 size_t generation=0;bool beforeReference=false;
 QString referenceLabel;
 void draw(){
  for(auto* c:curves)delete c;curves.clear();if(!data||!result)return;
  int row=table->currentRow();double low=params.start,high=params.end;
  if(row>=0&&size_t(row)<result->windows.size()){low=result->windows[row].start-30;high=result->windows[row].end+30;}
  int selected=signal->currentIndex();
  if(selected>=5){
   for(int which=0;which<2;++which){
    const auto source=which?reference:result;if(!source)continue;
    auto* curve=new QwtPlotCurve(which?"参考":"当前");QVector<QPointF> values;
    std::map<int,BladeFit::Bin> bins;
    for(const auto& w:source->windows)if(w.stable)bins[int(std::floor(w.wind.y/.5))].add(w.wind.y,selected==5?w.power.y:w.pitch.y);
    for(const auto& b:bins)values.append({b.second.x,b.second.y});
    curve->setSamples(values);curve->setPen(QPen(which?Qt::darkGray:Qt::blue,2));curve->attach(plot);curves.push_back(curve);
   }
   plot->setAxisTitle(QwtPlot::xBottom,"风速 (m/s)");plot->setAxisTitle(QwtPlot::yLeft,selected==5?"分箱功率 (kW)":"分箱桨距 (°)");
   plot->setTitle("原始趋势总览；表中差值按同风速及方向匹配");
   plot->setAxisAutoScale(QwtPlot::xBottom);plot->setAxisAutoScale(QwtPlot::yLeft);plot->replot();return;
  }
  plot->setTitle("");
  std::vector<int> roles=selected==0?std::vector<int>{BladeFit::Power}:selected==1?std::vector<int>{BladeFit::Rotor,BladeFit::Generator}:selected==2?std::vector<int>{BladeFit::Pitch,BladeFit::Pitch2,BladeFit::Pitch3}:selected==3?std::vector<int>{BladeFit::PitchCommand1,BladeFit::PitchCommand2,BladeFit::PitchCommand3}:std::vector<int>{BladeFit::Wind};
  const QStringList labels={"风速","功率","叶轮转速","发电机转速","1号桨距","绝对风向","对风角","转矩","状态","温度","故障","限发","启停","偏航","方位","功率指令","2号桨距","3号桨距","1号指令","2号指令","3号指令"};
  int color=0;
  for(int role:roles){const auto& points=data->at(role);QVector<QPointF> values;
   auto first=std::lower_bound(points.begin(),points.end(),low,[](const auto& p,double t){return p.x<t;});
   auto last=std::upper_bound(points.begin(),points.end(),high,[](double t,const auto& p){return t<p.x;});
   const size_t count=size_t(last-first),step=std::max<size_t>(1,(count+49999)/50000);
   for(auto it=first;it<last;){values.append({it->x,it->y});if(size_t(last-it)<=step)break;it+=step;}
   if(values.empty())continue;auto* curve=new QwtPlotCurve(labels.value(role));curve->setSamples(values);curve->setPen(QPen(QColor::fromHsv((color++*110+210)%360,190,180),1.5));curve->attach(plot);curves.push_back(curve);
  }
  plot->setAxisTitle(QwtPlot::xBottom,"原始时间 (s)");
  plot->setAxisTitle(QwtPlot::yLeft,selected==0?"功率 (kW)":selected==1?"转速 (rpm)":selected==4?"风速 (m/s)":"桨距角 (°)");
  plot->setAxisAutoScale(QwtPlot::xBottom);plot->setAxisAutoScale(QwtPlot::yLeft);plot->replot();
 }
 void fill(){
  table->setRowCount(result?int(result->windows.size()):0);
  if(!result)return;
  if(beforeReference)for(auto& w:result->windows)if(std::isfinite(w.delta))w.reason="校零前后对照：功率差为当前减调整前；结合覆盖与现场记录评估";
  auto number=[](double v){return std::isfinite(v)?QString::number(v,'f',2):QString("—");};
  for(int i=0;i<table->rowCount();++i){const auto& w=result->windows[size_t(i)];
   QStringList cells{number(w.start),number(w.end),number(w.wind.y),number(w.power.y),number(w.pitch.y),number(w.axisSpread),number(w.tracking),number(w.delta),number(w.pitchDelta),QString::number(qulonglong(w.n)),QString::fromStdString(w.reason)};
   for(int j=0;j<cells.size();++j)table->setItem(i,j,new QTableWidgetItem(cells[j]));
  }
  table->resizeColumnsToContents();
  QStringList warnings;for(auto& w:result->warnings)warnings<<QString::fromStdString(w);
  status->setText(QString("输入 %1，保留 %2，时间匹配/缺测 %3，物理无效 %4，工况排除 %5，短或动态片段 %6。%7")
   .arg(qulonglong(result->input)).arg(qulonglong(result->accepted)).arg(qulonglong(result->alignment)).arg(qulonglong(result->invalid)).arg(qulonglong(result->operating)).arg(qulonglong(result->shortWindows)).arg(warnings.join("；")));
  if(table->rowCount())table->selectRow(0);draw();
 }
public:
 Panel(QWidget* parent=nullptr):QWidget(parent){
  setObjectName("m57Panel");auto* layout=new QVBoxLayout(this);auto* tools=new QHBoxLayout;layout->addLayout(tools);
  auto* referenceButton=new QPushButton("将当前结果设为健康参考");tools->addWidget(referenceButton);
  auto* before=new QPushButton("将当前设为校零前");tools->addWidget(before);
  auto* clear=new QPushButton("清除参考");tools->addWidget(clear);
  signal=new QComboBox;signal->addItems({"功率证据","转速证据","三轴桨距反馈","三轴指令","风速证据","功率对标总览","桨距对标总览"});tools->addWidget(signal);
  auto* exportButton=new QPushButton("导出筛查报告");tools->addWidget(exportButton);
  auto* cancelButton=new QPushButton("取消");tools->addWidget(cancelButton);
  status=new QLabel("在测点与机组参数中关联录波信号，确认当前机组参数，再获取数据。健康参考可选。");status->setWordWrap(true);layout->addWidget(status);
  plot=new QwtPlot(this);plot->insertLegend(new QwtLegend,QwtPlot::TopLegend);layout->addWidget(plot,1);
  table=new QTableWidget;table->setObjectName("m57Results");table->setColumnCount(11);table->setHorizontalHeaderLabels({"开始秒","结束秒","风速m/s","功率kW","平均桨距°","三轴角差°","跟随差°","功率差kW","桨距差°","记录数","结论与核查建议"});
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->setSelectionBehavior(QAbstractItemView::SelectRows);table->setMaximumHeight(250);layout->addWidget(table);
  connect(table,&QTableWidget::cellClicked,this,[this]{draw();});connect(signal,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{draw();});
  connect(cancelButton,&QPushButton::clicked,this,[this]{++generation;if(cancel)cancel->store(true);status->setText("已取消，请重新获取数据");});
  connect(referenceButton,&QPushButton::clicked,this,[this]{
   if(!result||result->accepted==0)return;
   if(QMessageBox::question(this,"健康参考","请确认当前数据来自已核实机械校零正确的本机时期或同型机组，叶片及控制版本一致。设为本次会话健康参考？")!=QMessageBox::Yes)return;
   reference=std::make_shared<BladePitch::Result>(*result);referenceParams=params;beforeReference=false;referenceLabel="已确认健康参考";status->setText("健康参考已保存在本次会话。切换当前录波或时间范围后点击获取数据进行对照。");
  });
  connect(before,&QPushButton::clicked,this,[this]{if(!result||!result->accepted)return;
   reference=std::make_shared<BladePitch::Result>(*result);referenceParams=params;beforeReference=true;referenceLabel="校零前对照";
   status->setText("调整前数据已保存到本次会话，请切换到调整后数据并获取；对照结果仅比较变化。");
  });
  connect(clear,&QPushButton::clicked,this,[this]{reference.reset();status->setText("参考已清除，请重新获取数据");});
  connect(exportButton,&QPushButton::clicked,this,[this]{
   if(!result)return;auto path=QFileDialog::getSaveFileName(this,"导出M57报告",{},"CSV (*.csv)");if(path.isEmpty())return;QSaveFile file(path);
   if(!file.open(QIODevice::WriteOnly)){QMessageBox::warning(this,"导出失败",file.errorString());return;}
   file.write("\xef\xbb\xbf");auto write=[&](QStringList row){for(auto& cell:row){cell.replace('"',"\"\"");cell='"'+cell+'"';}file.write((row.join(',')+"\n").toUtf8());};
   write({"M57 桨距机械零位筛查","3.17.0.35",reference?referenceLabel:"无参考"});write({status->text()});
   write({"额定功率kW",QString::number(params.rated),"切入/额定/切出m/s",QString("%1/%2/%3").arg(params.cutIn).arg(params.ratedWind).arg(params.cutOut),"时间容差s",QString::number(params.tolerance)});
   write({"规则","60秒窗口；至少5点、30秒覆盖、最大间隔15秒；风速SD≤0.5，桨距SD≤1°，功率与转速相对SD≤5%；参考同0.1m/s箱、同45°方向、同控制区间至少3片段；反馈差>0.5°为核查线索。"});
   QStringList headers;for(int j=0;j<table->columnCount();++j)headers<<table->horizontalHeaderItem(j)->text();write(headers);
   for(int i=0;i<table->rowCount();++i){QStringList row;for(int j=0;j<table->columnCount();++j)row<<table->item(i,j)->text();write(row);}
   if(!file.commit())QMessageBox::warning(this,"导出失败",file.errorString());
  });
 }
 ~Panel(){if(cancel)cancel->store(true);}
 void run(std::shared_ptr<const BladeFit::Channels> channels,const BladeFit::Params& p){
  if(cancel)cancel->store(true);cancel=std::make_shared<std::atomic_bool>(false);auto stop=cancel;const auto ticket=++generation;
  setProperty("m57Ready",false);data=channels;params=p;result.reset();table->setRowCount(0);
  auto base=reference;
  if(base&&(p.rated!=referenceParams.rated||p.ratedWind!=referenceParams.ratedWind||p.generator!=referenceParams.generator)){
   status->setText("当前机组参数与参考不同，请清除并重新选择健康参考");return;
  }
  status->setText("正在筛查完整录波…");
  BladeTrend::background<std::shared_ptr<BladePitch::Result>>(this,[channels,p,base,stop]{return std::make_shared<BladePitch::Result>(BladePitch::analyze(*channels,p,base.get(),stop.get()));},
   [this,ticket](std::shared_ptr<BladePitch::Result> value,QString error){if(ticket!=generation)return;if(!value){status->setText(error);return;}result=value;fill();setProperty("m57Ready",true);});
 }
};
}

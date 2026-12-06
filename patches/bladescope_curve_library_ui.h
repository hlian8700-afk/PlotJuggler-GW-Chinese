#pragma once
#include "bladescope_curve_library.h"
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QMessageBox>
#include <functional>
#include "qwt_plot.h"
#include "qwt_plot_curve.h"
namespace BladeCurves {
class Picker:public QWidget{
 QJsonArray curves;QComboBox *manufacturer,*model,*version;QLineEdit* search;QLabel* info;
 QwtPlot* plot;QwtPlotCurve* curve;bool changed=false,validStore=true;
 std::function<void(QJsonObject)> apply;
 QJsonObject selected()const{const int index=version->currentData().toInt();return version->currentIndex()<0?QJsonObject():curves[index].toObject();}
 void versions(){
  version->clear();
  for(int i=0;i<curves.size();++i){const auto c=curves[i].toObject();if(identity(c["model"].toString())==model->currentData().toString())
    version->addItem(c["source"].toString()+" ["+c["column"].toString()+"] "+c["hash"].toString().left(8),i);
  }preview();
 }
 void models(){
  const auto old=model->currentData().toString();model->clear();QSet<QString> names;
  for(const auto& item:curves){const auto c=item.toObject();const auto name=c["model"].toString(),key=identity(name);
   if(manufacturer->currentIndex()>0&&manufacturer->currentText()!=c["vendor"].toString())continue;
   if(!name.contains(search->text().trimmed(),Qt::CaseInsensitive)||names.contains(key))continue;
   names.insert(key);model->addItem(name,key);
  }
  int index=model->findData(old);if(index>=0)model->setCurrentIndex(index);versions();
 }
 void manufacturers(){
  const auto old=manufacturer->currentText();manufacturer->clear();manufacturer->addItem("全部厂家");
  QSet<QString> vendors;for(const auto& c:curves)vendors.insert(c.toObject()["vendor"].toString());
  auto names=vendors.values();names.sort();manufacturer->addItems(names);
  int index=manufacturer->findText(old);if(index>=0)manufacturer->setCurrentIndex(index);models();
 }
 void preview(){
  const auto c=selected();QVector<QPointF> points;double peak=0;
  for(const auto& p:c["points"].toArray()){const auto a=p.toArray();points.append({a[0].toDouble(),a[1].toDouble()});peak=std::max(peak,a[1].toDouble());}
  curve->setSamples(points);plot->setAxisScale(QwtPlot::xBottom,0,20);plot->setAxisAutoScale(QwtPlot::yLeft);plot->replot();
  info->setText(c.isEmpty()?"请选择曲线；当前分析的曲线不会自动改变":QString("%1｜%2｜%3个点｜最高 %4 kW\n来源 %5，工作表序号 %6，%7列；缺失 %8 点（不补零）；预览按原始采样点连线\n%9\n%10")
    .arg(c["vendor"].toString(),c["model"].toString()).arg(points.size()).arg(peak)
    .arg(c["source"].toString()).arg(c["sheetIndex"].toInt()).arg(c["column"].toString()).arg(c["missing"].toInt())
    .arg(c["status"].toString(),c["notes"].toString()));
 }
public:
 Picker(std::function<void(QJsonObject)> onApply,QWidget* parent=nullptr):QWidget(parent),apply(std::move(onApply)){
  setObjectName("powerCurveLibrary");auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);
  auto* line=new QHBoxLayout;layout->addLayout(line);
  manufacturer=new QComboBox;manufacturer->setObjectName("curveVendor");
  model=new QComboBox;model->setObjectName("curveModel");model->setMinimumContentsLength(16);
  version=new QComboBox;version->setObjectName("curveVersion");
  search=new QLineEdit;search->setPlaceholderText("搜索机型");line->addWidget(manufacturer);line->addWidget(search);line->addWidget(model,1);line->addWidget(version);
  auto* actions=new QHBoxLayout;layout->addLayout(actions);auto* importButton=new QPushButton("导入/更新功率曲线库 XLSX");
  auto* applyButton=new QPushButton("应用所选曲线");actions->addWidget(importButton);actions->addWidget(applyButton);actions->addStretch();
  info=new QLabel;info->setWordWrap(true);info->setTextInteractionFlags(Qt::TextSelectableByMouse);layout->addWidget(info);
  plot=new QwtPlot;plot->setMinimumHeight(130);plot->setMaximumHeight(220);plot->setAxisTitle(QwtPlot::xBottom,"风速 (m/s)");plot->setAxisTitle(QwtPlot::yLeft,"功率 (kW)");curve=new QwtPlotCurve;curve->setPen(QPen(Qt::darkBlue,2));curve->attach(plot);layout->addWidget(plot);
  try{curves=load();}catch(const std::exception& e){validStore=false;importButton->setEnabled(false);info->setText(QString::fromUtf8(e.what()));}
  connect(manufacturer,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{models();});
  connect(search,&QLineEdit::textChanged,this,[this]{models();});
  connect(model,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{versions();});
  connect(version,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{preview();});
  connect(applyButton,&QPushButton::clicked,this,[this]{auto value=selected();if(!value.isEmpty())apply(value);});
  connect(importButton,&QPushButton::clicked,this,[this]{
   auto path=QFileDialog::getOpenFileName(this,"导入/更新曲线库",{},"Excel (*.xlsx)");if(path.isEmpty())return;
   try{
    auto incoming=parse(path);int added=0,same=0;auto merged=merge(curves,incoming.curves,added,same);
    QDialog dialog(this);dialog.setWindowTitle("确认曲线库更新");dialog.resize(720,450);QVBoxLayout layout(&dialog);
    QLabel summary(QString("新增/新版本 %1；已有相同曲线 %2；同文件重复机型忽略 %3。旧库条目保留。点击窗口底部OK后保存。").arg(added).arg(same).arg(incoming.duplicates));summary.setWordWrap(true);layout.addWidget(&summary);
    QPlainTextEdit text;text.setReadOnly(true);QStringList lines;
    for(const auto& c:incoming.curves){auto item=c.toObject();lines<<item["vendor"].toString()+" / "+item["model"].toString()+" / "+item["column"].toString()+"列";}
    lines+=incoming.warnings;text.setPlainText(lines.join("\n"));layout.addWidget(&text);
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout.addWidget(&buttons);
    connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted)return;changed|=curves!=merged;curves=merged;manufacturers();
   }catch(const std::exception& e){QMessageBox::warning(this,"曲线导入",QString::fromUtf8(e.what()));}
  });
  if(validStore)manufacturers();
 }
 void commit(){if(changed){if(!validStore)throw std::runtime_error("曲线库读取失败，禁止覆盖");save(curves);changed=false;}}
};
}

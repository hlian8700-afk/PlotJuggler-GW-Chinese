#pragma once
#include "bladescope_trend.h"
#include "bladescope_fit_xlsx.h"
#include <QHelpEvent>
#include <QGroupBox>
#include <QToolTip>
#include "bladescope_time_display.h"
#include <QSaveFile>
#include "qwt_plot_picker.h"
#include "qwt_picker_machine.h"
#include <QTextStream>
#include <deque>
#include <QTimeZone>
#include "bladescope_yaw_ui.h"
#include "bladescope_pitch_panel.h"
#include "bladescope_curve_library_ui.h"
#include "bladescope_auto_fill.h"
#include "bladescope_ui_shared.h"
#include "qwt_legend.h"
#include "qwt_plot_marker.h"
#include "qwt_symbol.h"

namespace BladeFitUI
{
using namespace BladeFit;
constexpr int M56=NKind,M57=NKind+1;
inline const QStringList& kinds()
{
  static const QStringList names={"M01 风速–功率","M02 风速分布","M03 Cp–λ","M05 风速–Cp","M06 风速–λ",
    "M11 风向玫瑰图","M12 风向–风速","M21 风速–转速","M22 风速–桨距角","M23 风速–对风角度",
    "M35 转速–Cp","M41 叶轮–发电机转速","M32 转速–功率","M34 转速–转矩百分比","M33 转速–换算转矩",
    "M51 室外温度–Cp","M52 对风角度–Cp","M53 桨距角–Cp","M55 月份–Cp","M56 对风分析","M57 桨距零位异常筛查"};
  return names;
}
inline const QStringList& roles()
{
  static const QStringList names={"风速 (m/s)","有功功率 (kW)","叶轮转速 (rpm)","发电机转速 (rpm)",
    "桨距角 (°)","绝对风向 (°)","对风角度 (°)","转矩（单位见下方）","运行状态码","室外温度 (°C)","故障标志","限功率标志","启停过渡标志","偏航活动标志（0 为静止）","机舱方位角（°，M56可选）","有功限值指令（kW，可选）","2号桨距反馈 (°)","3号桨距反馈 (°)","1号桨距指令 (°)","2号桨距指令 (°)","3号桨距指令 (°)"};
  return names;
}
inline QString num(double x){return std::isfinite(x)?QString::number(x,'g',12):QString();}
inline QStringList axes(int k)
{
  static const QStringList x={"风速 (m/s)","风速 (m/s)","叶尖速比 λ","风速 (m/s)","风速 (m/s)","东西","风向 (°)","风速 (m/s)","风速 (m/s)","风速 (m/s)","转速 (rpm)","叶轮转速 (rpm)","发电机转速 (rpm)","发电机转速 (rpm)","发电机转速 (rpm)","温度 (°C)","对风角度 (°)","桨距角 (°)","月份"};
  static const QStringList y={"功率 (kW)","频率 (%)","电功率口径 Cp","电功率口径 Cp","叶尖速比 λ","南北","风速 (m/s)","转速 (rpm)","桨距角 (°)","对风角度 (°)","电功率口径 Cp","发电机转速 (rpm)","功率 (kW)","转矩 (%)","估算转矩 (N·m)","电功率口径 Cp","电功率口径 Cp","电功率口径 Cp","电功率口径 Cp"};
  return {x.at(k),y.at(k)};
}
inline void saveCsv(QWidget* parent,const QString& title,const QVector<QStringList>& rows)
{
  const auto path=QFileDialog::getSaveFileName(parent,title,{},QStringLiteral("CSV (*.csv)"));
  if(path.isEmpty())return;
  QSaveFile file(path);
  if(file.open(QIODevice::WriteOnly)){
    file.write("\xef\xbb\xbf");
    QTextStream out(&file);out.setCodec("UTF-8");
    for(auto row:rows){
      for(auto& text:row){text.replace('"',QStringLiteral("\"\""));text='"'+text+'"';}
      out<<row.join(',')<<'\n';
    }
    out.flush();if(out.status()==QTextStream::Ok && file.commit())return;
  }
  QMessageBox::warning(parent,title,file.errorString());
}

inline void profileControls(QVBoxLayout* layout, QDialog* parent, QString id, QString title,
                            std::function<QJsonObject()> capture, std::function<void(const QJsonObject&)> apply,
                            std::function<bool(const QJsonObject&)> validate)
{
  const auto key = QStringLiteral("BladeScope/fitProfiles/") + id;
  auto profiles = std::make_shared<QJsonObject>(
      QJsonDocument::fromJson(QSettings().value(key).toByteArray()).object());
  auto* row = new QHBoxLayout;
  auto* names = new QComboBox;
  names->setEditable(true);
  names->setInsertPolicy(QComboBox::NoInsert);
  names->lineEdit()->setPlaceholderText(title);
  names->addItems(profiles->keys());
  row->addWidget(names, 1);
  layout->insertLayout(0, row);
  auto persist = [=](const QString& selected) {
    QSettings().setValue(key, QJsonDocument(*profiles).toJson(QJsonDocument::Compact));
    names->clear();
    names->addItems(profiles->keys());
    names->setEditText(selected);
  };
  auto warning = [=](const QString& message) { QMessageBox::warning(parent, title, message); };
  auto button = [&](QString label, auto callback) {
    auto* control = new QPushButton(label);
    row->addWidget(control);
    QObject::connect(control, &QPushButton::clicked, parent, callback);
  };
  button(QStringLiteral("载入"), [=] {
    const auto name = names->currentText().trimmed();
    if (profiles->contains(name)) apply(profiles->value(name).toObject());
    else warning(QStringLiteral("请选择已保存的组。"));
  });
  button(QStringLiteral("保存"), [=] {
    const auto name = names->currentText().trimmed();
    if (name.isEmpty()) { warning(QStringLiteral("请输入组名。")); return; }
    try {
      const auto values = capture();
      if (profiles->contains(name) && QMessageBox::question(parent, title,
          QStringLiteral("覆盖同名组？")) != QMessageBox::Yes) return;
      profiles->insert(name, values);
      persist(name);
    } catch (const std::exception& ex) { warning(QString::fromUtf8(ex.what())); }
  });
  button(QStringLiteral("重命名"), [=] {
    const auto name = names->currentText().trimmed();
    if (!profiles->contains(name)) return;
    bool ok = false;
    const auto next = QInputDialog::getText(parent, title, QStringLiteral("新组名"),
                                           QLineEdit::Normal, name, &ok).trimmed();
    if (!ok || next.isEmpty() || next == name) return;
    if (profiles->contains(next)) { warning(QStringLiteral("组名已存在。")); return; }
    const auto values = profiles->take(name);
    profiles->insert(next, values);
    persist(next);
  });
  button(QStringLiteral("删除"), [=] {
    const auto name = names->currentText().trimmed();
    if (profiles->contains(name) && QMessageBox::question(parent, title,
        QStringLiteral("删除选定组？")) == QMessageBox::Yes) {
      profiles->remove(name);
      persist({});
    }
  });
  button(QStringLiteral("导入"), [=] {
    const auto path = QFileDialog::getOpenFileName(parent, title, {}, "JSON (*.json)");
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024*1024) {
      warning(QStringLiteral("无法读取配置文件或文件过大。")); return;
    }
    const auto doc = QJsonDocument::fromJson(file.readAll()).object();
    const auto name = doc.value("name").toString().trimmed();
    const auto values = doc.value("values").toObject();
    if (doc.value("version").toInt() != 1 || doc.value("type").toString() != id ||
        name.isEmpty() || !doc.value("values").isObject() || !validate(values)) {
      warning(QStringLiteral("文件类型、版本或内容不符合此组的配置格式。")); return;
    }
    QString target = name;
    for (int n=2; profiles->contains(target); ++n)
      target = QStringLiteral("%1 (%2)").arg(name).arg(n);
    profiles->insert(target, values);
    persist(target);
    apply(values);
  });
  button(QStringLiteral("导出"), [=] {
    const auto name = names->currentText().trimmed();
    if (!profiles->contains(name)) { warning(QStringLiteral("请先保存并选中要导出的组。")); return; }
    auto path = QFileDialog::getSaveFileName(parent, title, id + ".json", "JSON (*.json)");
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += ".json";
    QSaveFile file(path);
    const auto bytes = QJsonDocument(QJsonObject{{"version",1},{"type",id},{"name",name},
                                                 {"values",profiles->value(name)}}).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
      warning(QStringLiteral("无法保存配置文件。"));
  });
}

inline bool absoluteYawBinding(const QString& yaw,const QString& direction,const QVariantMap& meta)
{
  const auto raw=meta.value("raw",yaw).toString();
  return !yaw.isEmpty()&&(yaw==direction||raw.contains("WTUR.Wdir.Ra.F32.abs",Qt::CaseInsensitive)||
    raw.contains("绝对风向")||meta.value("cn").toString().contains("绝对风向"));
}

struct Snapshot
{
  std::shared_ptr<const Channels> channels;
  Params params;
  Masks excluded,marked;
  QString name,yawInputError;
  std::map<int,std::shared_ptr<const Result>> cache;
  QJsonObject yawConfig,analysisConfig;
  std::shared_ptr<const BladeYaw::Result> yawResult;
};
inline QStringList defaults()
{
  return {"grWindSpeed;风速实时值;风速","grGridActivePower;有功功率;电网有功功率",
    "grRotorSpeed1;叶轮转速","grGeneratorSpeed;发电机转速","grPitchAngleA;桨距角",
    "绝对风向;环境风向","对风角度;偏航误差","发电机转矩百分比","机组运行模式","室外温度;环境温度","故障标志","限功率标志","启停过渡标志","偏航活动标志","","","WTPS.Ang.Ra.F32.blade2","WTPS.Ang.Ra.F32.blade3","","",""};
}

class SelectionGuide : public QWidget
{
  QPoint first,last;
  bool line=false;
public:
  explicit SelectionGuide(QWidget* parent):QWidget(parent)
  {setAttribute(Qt::WA_TransparentForMouseEvents);hide();}
  void updateDrag(QPoint a,QPoint b,bool boundary)
  {first=a;last=b;line=boundary;setGeometry(parentWidget()->rect());show();raise();update();}
protected:
  void paintEvent(QPaintEvent*) override
  {
    QPainter painter(this);QColor c=palette().color(QPalette::Highlight);
    painter.setPen(QPen(c,2,Qt::DashLine));
    if(line)painter.drawLine(first,last);
    else{c.setAlpha(40);painter.setBrush(c);painter.drawRect(QRect(first,last).normalized());}
  }
};

class AnalysisPlot final : public PlotWidget
{
public:
  using PlotWidget::PlotWidget;
  using PlotWidgetBase::qwtPlot;
};

class Panel : public QWidget
{
  BladePitchUI::Panel* pitchPanel=nullptr;
  QWidget *fitTools=nullptr,*fitOutput=nullptr;
  PJ::PlotDataMapRef& source;
  PJ::PlotDataMapRef shown;
  AnalysisPlot* plot=nullptr;
  QComboBox *kind,*select,*roseMetric;
  QCheckBox *density;
  QComboBox* sampleStyle;
  QComboBox* torqueOutput=nullptr;
  QLabel* status;
  QLabel* emptyHint=nullptr;
  QWidget* canvas;
  QToolButton* poolMenu;
  QMenu* compareMenu;
  QJsonObject config;
  QJsonObject workspaceContext;
  std::shared_ptr<Snapshot> current;
  std::vector<std::shared_ptr<Snapshot>> pool;
  std::shared_ptr<const Result> active;
  std::vector<std::pair<QString,std::shared_ptr<const Result>>> comparisons;
  std::vector<std::pair<Masks,Masks>> undoStack;
  QVector<QStringList> stats,report;
  int loadGeneration=0;
  bool dirty=true;
  std::shared_ptr<std::atomic_bool> stop;
  QTimer* refreshTimer;
  QwtPlotPicker* cursor;
  int generation=0,displayKind=-1;
  bool selecting=false;
  QPoint begin;
  SelectionGuide* rubber;
  QList<bool> visibleLayers{true,true,true,true};
  std::vector<std::pair<QwtPlotCurve*,int>> layers;
  QwtPlotMarker* yawZero=nullptr;
  QComboBox *yawSector,*yawView,*yawUnit,*yawWind;
  QCheckBox* yawSpread;
  QWidget* yawControls;
  AnalysisPlot* yawDifference=nullptr;
  PJ::PlotDataMapRef yawDifferenceData;
  QTabWidget* yawTables;
  std::array<QTableWidget*,5> yawTable{};
  QVector<QStringList> yawPairRows,yawBinRows,yawQualityRows,yawPeakRows,yawPeakBinRows;
  std::shared_ptr<const BladeYaw::Result> yawActive;
  QSplitter* plotSplit;
  QPushButton* yawExpand;
  int selectedYawBin=-1;
  std::vector<QwtPlotCurve*> yawDiffCurves;

  QString resolve(int role,const QStringList& names,const QVariantMap& aliases) const
  {
    const auto candidates=config.value("role"+QString::number(role)).toString(defaults()[role]).split(';',Qt::SkipEmptyParts);
    for(auto c:candidates){
      c=c.trimmed();
      const int index=names.indexOf(c);
      if(index>=0)return names[index];
      for(const auto& name:names)
        if(name.compare(c,Qt::CaseInsensitive)==0 || aliases.value(name).toString()==c)return name;
    }
    return {};
  }
  Params parameters() const
  {
    Params p;
    const auto n=[&](const char* key,double initial){return config.value(key).toDouble(initial);};
    p.rated=n("rated",0);p.diameter=n("diameter",0);p.rho=n("rho",1.225);
    p.ratio=n("ratio",1);p.rpm=n("rpm",0);p.cutIn=n("cutIn",3);p.cutOut=n("cutOut",25);
    p.ratedWind=n("ratedWind",0);p.width=n("width",.5);p.tolerance=n("tolerance",1);
    p.efficiency=n("efficiency",1);p.sectors=int(n("sectors",16));p.degree=int(n("degree",4));
    p.torqueDegree=int(n("torqueDegree",2));p.normal=int(n("normal",0));p.filterState=config.value("filterState").toBool();
    p.torqueUnit=config.value("torqueUnit").toInt(Percent);
    p.ratedTorque=n("ratedTorque",0);p.rpmWidth=n("rpmWidth",0);p.torqueFitMin=n("torqueFitMin",0);
    p.powerSmooth=config.value("powerSmooth").toBool(true);
    p.powerSmoothWindow=int(n("powerSmoothWindow",11));p.powerMinBinSamples=int(n("powerMinBinSamples",3));
    p.powerFitMinRpm=n("powerFitMinRpm",0);p.powerFitMinPower=n("powerFitMinPower",0);
    p.torqueNonnegative=config.value("torqueNonnegative").toBool(true);
    p.rejectFlags=config.value("rejectFlags").toBool(true);
    p.generator=config.value("generator").toBool();p.absoluteYaw=config.value("absoluteYaw").toBool(true);
    for(int i=0;i<NRoles;++i){
      const auto bounds=config.value("limit"+QString::number(i)).toArray();
      if(bounds.size()==2)p.limits[i]={bounds[0].toDouble(),bounds[1].toDouble()};
    }
    if(config.contains("start"))p.start=n("start",0);
    if(config.contains("end"))p.end=n("end",0);
    for(auto v:config.value("reference").toArray()){
      auto pair=v.toArray();p.reference.push_back({pair[0].toDouble(),pair[1].toDouble()});
    }
    return p;
  }
  QStringList available() const
  {
    QStringList result;for(const auto& it:source.numeric)result<<QString::fromStdString(it.first);
    result.sort(Qt::CaseInsensitive);return result;
  }
  void refreshKinds()
  {
    auto names=available();auto aliases=qApp->property("bladeScopeTagAliases").toMap();const auto p=parameters();
    auto* model=qobject_cast<QStandardItemModel*>(kind->model());
    for(int k=0;k<=M57;++k){
      QStringList missingRoles;
      if(k==M57){model->item(k)->setEnabled(true);continue;}
      auto needed=k==M56?std::vector<int>{Wind,Power,Yaw}:required(k,p);
      if(k==M56&&resolve(Yaw,names,aliases).isEmpty())needed={Wind,Power,Direction,NacelleHeading};
      for(auto role:needed) if(resolve(role,names,aliases).isEmpty())missingRoles<<roles()[role];
      auto* item=model->item(k);item->setEnabled(missingRoles.isEmpty());
      item->setToolTip(missingRoles.isEmpty()?QString():QStringLiteral("缺少 ")+missingRoles.join("、"));
    }
  }
  void persist()
  {
    QSettings().setValue("BladeScope/curveAnalysis",QJsonDocument(config).toJson(QJsonDocument::Compact));
  }
  bool settings()
  {
    QDialog d(this);d.setWindowTitle(QStringLiteral("测点关联和机组参数"));BladeUI::fitDialog(d);
    QVBoxLayout layout(&d);
    auto* templates=new QHBoxLayout;layout.addLayout(templates);
    auto* templateName=new QComboBox;templateName->setEditable(true);
    QSettings saved;
    auto library=QJsonDocument::fromJson(saved.value("BladeScope/fitTemplates").toByteArray()).object();
    templateName->addItems(library.keys());templates->addWidget(templateName,1);
    auto* use=new QPushButton(QStringLiteral("载入模板"));templates->addWidget(use);
    auto* keep=new QCheckBox(QStringLiteral("同时保存为模板"));templates->addWidget(keep);
    const auto groups=QJsonDocument::fromJson(saved.value("BladeScope/measurementGroups").toByteArray()).object();
    auto* groupBox=new BladeUI::GroupCombo;groupBox->addItem(QStringLiteral("所有测点"));for(const auto& name:groups.keys())groupBox->addItem(name,name);layout.addWidget(groupBox);
    auto* pages=new QTabWidget;layout.addWidget(pages,1);
    auto* mappingPage=new QWidget;
    auto* mappingLayout=new QVBoxLayout(mappingPage);
    auto* unitRow=new QHBoxLayout;
    unitRow->addWidget(new QLabel(QStringLiteral("转矩测点输入单位")));
    auto* torqueUnit=new QComboBox;torqueUnit->addItems({"%","N·m","kN·m"});
    torqueUnit->setCurrentIndex(config.value("torqueUnit").toInt(Percent));
    unitRow->addWidget(torqueUnit);unitRow->addStretch();mappingLayout->addLayout(unitRow);
    torqueUnit->setEnabled(kind->currentIndex()==M34);
    auto* torqueNote=new QLabel(kind->currentIndex()==M33?
      QStringLiteral("M33 使用有功功率、发电机转速和效率换算转矩；不读取转矩测点，输入单位不适用。输出 N·m。"):
      QStringLiteral("M34 根据所选原始单位换算为 %；请按点表确认输入单位，不能只修改标签。"));
    torqueNote->setWordWrap(true);mappingLayout->addWidget(torqueNote);
    auto* mapping=new QTableWidget(NRoles,4);
    mappingLayout->addWidget(mapping);
    pages->addTab(mappingPage,QStringLiteral("测点关联"));
    mapping->setHorizontalHeaderLabels({"物理量","测点或别名（分号分隔）","有效下限","有效上限"});
    mapping->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
    mapping->verticalHeader()->hide();mapping->setColumnWidth(0,200);
    mapping->horizontalHeader()->setMinimumSectionSize(85);
    auto names=available();auto aliases=qApp->property("bladeScopeTagAliases").toMap();
    std::array<QComboBox*,NRoles> selectors;
    for(int i=0;i<NRoles;++i){
      auto* label=new QTableWidgetItem(roles()[i]);label->setToolTip(roles()[i]);label->setFlags(Qt::ItemIsEnabled);
      if(i==NacelleHeading||i==PowerLimitKW)label->setToolTip(i==NacelleHeading?"M56 可选：已有对风角时留空。缺少时与同基准绝对风向相减。":"M56 可选：允许输出的功率值，单位 kW；不能填 0/1 限功率状态。");mapping->setItem(i,0,label);
      auto* combo=new QComboBox;combo->setEditable(true);combo->addItems(names);
      combo->completer()->setFilterMode(Qt::MatchContains);combo->setInsertPolicy(QComboBox::NoInsert);
      combo->setEditText(config.value("role"+QString::number(i)).toString(defaults()[i]));
      selectors[i]=combo;mapping->setCellWidget(i,1,combo);
      auto lim=config.value("limit"+QString::number(i)).toArray();
      for(int j=0;j<2;++j)mapping->setItem(i,j+2,new QTableWidgetItem(lim.size()==2?num(lim[j].toDouble()):QString()));
    }
    std::vector<BladeAuto::Signal> autoSignals;
    const auto signalMeta=qApp->property("bladeScopeSourceLabels").toMap();
    for(const auto& name:names){
      const auto found=source.numeric.find(name.toStdString());bool valid=false;
      if(found!=source.numeric.end())for(size_t n=0;n<found->second.size();++n){const auto pt=found->second.at(n);if(std::isfinite(pt.x)&&std::isfinite(pt.y)){valid=true;break;}}
      auto meta=signalMeta.value(name).toMap();
      if(meta.value("cn").toString().isEmpty())meta["cn"]=aliases.value(name);
      autoSignals.push_back({name,meta.value("raw",name).toString(),meta.value("cn",aliases.value(name)).toString(),
        meta.value("unit").toString(),meta.value("kind").toString(),valid});
    }
    auto resolveEdited=[&](QString text){
      QStringList matches;
      for(const auto& token:text.split(';',Qt::SkipEmptyParts))for(const auto& s:autoSignals){
        if(!s.valid)continue;const auto value=token.trimmed();
        if(s.key.compare(value,Qt::CaseInsensitive)==0){matches=QStringList{s.key};return matches;}
        if(s.raw.compare(value,Qt::CaseInsensitive)==0||s.cn==value)if(!matches.contains(s.key))matches<<s.key;
      }
      return matches;
    };
    auto* autoActions=new QHBoxLayout;auto* autoFill=new QPushButton("自动识别填充测点");
    auto* undoFill=new QPushButton("撤销自动填充");undoFill->setEnabled(false);
    auto* mappingStatus=new QLabel;mappingStatus->setWordWrap(true);
    autoActions->addWidget(autoFill);autoActions->addWidget(undoFill);autoActions->addWidget(mappingStatus,1);
    mappingLayout->insertLayout(0,autoActions);
    auto refreshMapping=[&]{
      int found=0,pending=0,missing=0;
      for(int role=0;role<NRoles;++role){
        const auto matches=resolveEdited(selectors[role]->currentText());auto* item=mapping->item(role,0);
        const bool uncertain=selectors[role]->property("autoPending").toBool()||matches.size()>1;
        QString detail=roles()[role];
        if(uncertain){item->setForeground(QColor("#2878d0"));++pending;detail+="\n待核对："+selectors[role]->property("autoReason").toString();}
        else if(matches.isEmpty()){item->setForeground(QColor("#d64545"));++missing;detail+="\n未关联、名称不存在或没有有效数值";}
        else{item->setForeground(d.palette().brush(QPalette::Text));++found;detail+="\n当前有效关联："+matches.front();}
        if(role==NacelleHeading)detail+="\nM56可选，缺少直接对风角时才使用。";
        if(role==PowerLimitKW)detail+="\n可选kW功率限值，不能填限功率状态码。";
        item->setToolTip(detail);selectors[role]->setToolTip(detail);
      }
      mappingStatus->setText(QString("有效 %1，待核对 %2，缺失 %3；红色缺失，蓝色待核对").arg(found).arg(pending).arg(missing));
    };
    for(int role=0;role<NRoles;++role){
      connect(selectors[role],&QComboBox::currentTextChanged,&d,[&,role](const QString&){refreshMapping();});
      connect(selectors[role]->lineEdit(),&QLineEdit::editingFinished,&d,[&,role]{if(resolveEdited(selectors[role]->currentText()).size()==1){selectors[role]->setProperty("autoPending",false);refreshMapping();}});
      connect(selectors[role],qOverload<int>(&QComboBox::activated),&d,[&,role](int){selectors[role]->setProperty("autoPending",false);refreshMapping();});
    }
    QStringList beforeFill;std::array<QVariant,NRoles> pendingBefore,reasonsBefore;
    connect(autoFill,&QPushButton::clicked,&d,[&]{
      if(names.isEmpty()){QMessageBox::information(&d,"自动识别","请先加载录波数据");return;}
      beforeFill.clear();
      for(int role=0;role<NRoles;++role){beforeFill<<selectors[role]->currentText();pendingBefore[role]=selectors[role]->property("autoPending");reasonsBefore[role]=selectors[role]->property("autoReason");}
      for(int role=0;role<NRoles;++role){
        const auto matches=resolveEdited(selectors[role]->currentText());
        if(matches.size()==1&&!selectors[role]->property("autoPending").toBool())continue;
        const auto candidates=BladeAuto::candidates(role,autoSignals);QStringList evidence;
        for(const auto& c:candidates)evidence<<c.key+"："+c.reason;
        const bool certain=candidates.size()==1&&candidates[0].score>=95&&!candidates[0].ambiguous;
        selectors[role]->setProperty("autoPending",!candidates.empty()&&!certain);
        selectors[role]->setProperty("autoReason",evidence.join("\n"));
        if(!certain&&!candidates.empty()){
          for(int j=int(candidates.size())-1;j>=0;--j){int index=selectors[role]->findText(candidates[size_t(j)].key);if(index>=0)selectors[role]->removeItem(index);selectors[role]->insertItem(0,candidates[size_t(j)].key);}
        }
        selectors[role]->setEditText(certain?candidates[0].key:QString());
      }
      undoFill->setEnabled(true);refreshMapping();
    });
    connect(undoFill,&QPushButton::clicked,&d,[&]{
      for(int role=0;role<NRoles&&role<beforeFill.size();++role){
        selectors[role]->setProperty("autoPending",pendingBefore[role]);selectors[role]->setProperty("autoReason",reasonsBefore[role]);selectors[role]->setEditText(beforeFill[role]);}
      undoFill->setEnabled(false);refreshMapping();
    });
    refreshMapping();
    connect(groupBox,qOverload<int>(&QComboBox::currentIndexChanged),&d,[&](int index){
      QStringList subset;
      if(!index)subset=names;
      else for(auto v:groups.value(groupBox->currentText()).toArray())if(names.contains(v.toString()))subset<<v.toString();
      for(auto* box:selectors){auto text=box->currentText();box->clear();box->addItems(subset);box->setEditText(text);}
    });
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);
    auto* formPage=new QWidget;auto* f=new QFormLayout(formPage);scroll->setWidget(formPage);
    auto* parameterPage=new QWidget;
    auto* parameterLayout=new QVBoxLayout(parameterPage);
    parameterLayout->addWidget(scroll);
    pages->addTab(parameterPage,QStringLiteral("机组与计算"));
    auto* yawSettings=new BladeYawUI::Settings(config.value("m56_config").toObject(),nullptr,kind->currentIndex()==M56&&yawView->currentIndex()==2,parameters());
    pages->addTab(yawSettings,QStringLiteral("M56 对风分析"));
    if(kind->currentIndex()==M56)pages->setCurrentWidget(yawSettings);
    QMap<QString,QLineEdit*> fields;
    auto parameter=[&](QString key,QString title,QString fallback){
      auto* e=new QLineEdit(config.contains(key)?num(config.value(key).toDouble()):fallback);
      fields.insert(key,e);f->addRow(title,e);
    };
    parameter("rated","额定功率 (kW)","");parameter("diameter","叶轮直径 (m)","");
    parameter("rho","空气密度 (kg/m³)","1.225");parameter("ratio","齿轮箱变比","1");
    parameter("rpm","当前转速轴的额定转速 (rpm)","");parameter("cutIn","切入风速 (m/s)","3");
    parameter("ratedWind","额定风速 (m/s)","");parameter("cutOut","切出风速 (m/s)","25");
    parameter("efficiency","发电机效率 (0–1)","1");parameter("width","横轴分箱宽度（风速为 m/s）","0.5");
    parameter("rpmWidth","转速分箱宽度 (rpm，留空沿用原宽度)","");
    parameter("ratedTorque","发电机额定转矩 (N·m，留空按功率/效率/额定转速计算)","");
    parameter("powerSmoothWindow","M32 平滑窗口（奇数箱数 1～101）","11");
    parameter("powerMinBinSamples","M32 每箱最低样本数","3");
    parameter("powerFitMinRpm","M32 拟合最低转速 (rpm，仅影响拟合)","0");
    parameter("powerFitMinPower","M32 拟合最低功率 (kW，仅影响拟合)","0");
    parameter("torqueFitMin","M33 / M34 拟合最低发电机转速 (rpm)","0");
    parameter("tolerance","最大时间匹配差 (s)","1");parameter("degree","Cp–λ 多项式阶数 (4–6)","4");
    parameter("torqueDegree","M33 / M34 转矩拟合阶数 (2–3)","2");
    parameter("start","起始时间（原始秒，可留空）","");parameter("end","结束时间（原始秒，可留空）","");
    parameter("normal","正常运行状态码","0");
    auto* powerSmooth=new QCheckBox(QStringLiteral("M32 平滑趋势拟合（取消则使用分箱插值）"));
    powerSmooth->setChecked(config.value("powerSmooth").toBool(true));f->addRow(powerSmooth);
    auto* state=new QCheckBox(QStringLiteral("仅保留正常运行状态"));state->setChecked(config.value("filterState").toBool());f->addRow(state);
    auto* nonnegative=new QCheckBox(QStringLiteral("M33 / M34 拟合输出下限为 0（保留原始散点）"));
    nonnegative->setChecked(config.value("torqueNonnegative").toBool(true));f->addRow(nonnegative);
    auto* flags=new QCheckBox(QStringLiteral("分析数据排除故障、限功率和启停记录"));
    flags->setChecked(config.value("rejectFlags").toBool(true));f->addRow(flags);
    auto* m56Filters=new QGroupBox("运行筛选（与机组页共用）");auto* filterLayout=new QVBoxLayout(m56Filters);
    auto* m56Flags=new QCheckBox(flags->text());m56Flags->setChecked(flags->isChecked());filterLayout->addWidget(m56Flags);
    connect(m56Flags,&QCheckBox::toggled,flags,&QCheckBox::setChecked);connect(flags,&QCheckBox::toggled,m56Flags,&QCheckBox::setChecked);
    auto* m56State=new QCheckBox(state->text());m56State->setChecked(state->isChecked());filterLayout->addWidget(m56State);
    connect(m56State,&QCheckBox::toggled,state,&QCheckBox::setChecked);connect(state,&QCheckBox::toggled,m56State,&QCheckBox::setChecked);
    auto* statusHint=new QLabel;statusHint->setWordWrap(true);filterLayout->addWidget(statusHint);
    auto updateFilterHint=[=]{
      QStringList lines;
      for(int role:{int(Pitch),int(FaultFlag),int(CurtailFlag),int(TransitionFlag),int(YawActiveFlag)})
        lines<<roles()[role]+(selectors[role]->currentText().trimmed().isEmpty()?"：未关联":"："+selectors[role]->currentText());
      lines<<"正常运行状态码在机组页设置；标志正常值按厂家点表核对。剔除数量见分析结果→数据质量。";
      statusHint->setText(lines.join("\n"));
    };
    for(int role:{int(Pitch),int(FaultFlag),int(CurtailFlag),int(TransitionFlag),int(YawActiveFlag)})
      connect(selectors[role],&QComboBox::currentTextChanged,&d,[=](const QString&){updateFilterHint();});
    updateFilterHint();yawSettings->layout()->addWidget(m56Filters);
    auto* gen=new QCheckBox(QStringLiteral("M21 / M35 使用发电机转速"));gen->setChecked(config.value("generator").toBool());f->addRow(gen);
    auto* abs=new QCheckBox(QStringLiteral("M23 使用对风偏差绝对值"));abs->setChecked(config.value("absoluteYaw").toBool(true));f->addRow(abs);
    auto* sectors=new QComboBox;sectors->addItems({"16","24"});sectors->setCurrentText(QString::number(config.value("sectors").toInt(16)));f->addRow(QStringLiteral("风玫瑰扇区"),sectors);
    QMap<QString,QPair<QCheckBox*,bool>> toggles{
      {"powerSmooth",{powerSmooth,true}}, {"generator",{gen,false}}, {"absoluteYaw",{abs,true}}, {"rejectFlags",{flags,true}},
      {"filterState",{state,false}}, {"torqueNonnegative",{nonnegative,true}}};
    auto captureMapping = [&] {
      QJsonObject values;
      values["torqueUnit"]=torqueUnit->currentIndex();
      for(int i=0;i<NRoles;++i){
        values["role"+QString::number(i)]=selectors[i]->currentText().trimmed();
        const auto a=mapping->item(i,2)->text().trimmed(), b=mapping->item(i,3)->text().trimmed();
        if(a.isEmpty() && b.isEmpty()) continue;
        bool okA,okB; const double lo=a.toDouble(&okA), hi=b.toDouble(&okB);
        if(!okA || !okB || !std::isfinite(lo) || !std::isfinite(hi) || lo>hi)
          throw std::runtime_error((roles()[i]+QStringLiteral("有效范围有误")).toStdString());
        values["limit"+QString::number(i)] = QJsonArray{lo,hi};
      }
      return values;
    };
    auto captureParameters = [&] {
      QJsonObject values;
      for(auto it=fields.cbegin();it!=fields.cend();++it){
        const auto text=it.value()->text().trimmed();
        if(text.isEmpty()) continue;
        bool ok; const double value=text.toDouble(&ok);
        if(!ok || !std::isfinite(value)) throw std::runtime_error("请输入有效数字");
        values[it.key()]=value;
      }
      for(auto it=toggles.cbegin();it!=toggles.cend();++it) values[it.key()]=it.value().first->isChecked();
      values["sectors"]=sectors->currentText().toInt();
      return values;
    };
    profileControls(mappingLayout,&d,"measurement-associations",QStringLiteral("测点关联组"),captureMapping,
      [&](const QJsonObject& values) {
        torqueUnit->setCurrentIndex(values.value("torqueUnit").toInt(Percent));
        for(int i=0;i<NRoles;++i){
          selectors[i]->setEditText(values.value("role"+QString::number(i)).toString());
          const auto limits=values.value("limit"+QString::number(i)).toArray();
          for(int j=0;j<2;++j) mapping->item(i,j+2)->setText(limits.size()==2?num(limits[j].toDouble()):QString());
        }
      }, [](const QJsonObject& values) {
        if(values.contains("torqueUnit") && (!values.value("torqueUnit").isDouble() ||
           values.value("torqueUnit").toDouble()!=values.value("torqueUnit").toInt() ||
           values.value("torqueUnit").toInt()<Percent || values.value("torqueUnit").toInt()>KiloNewtonMetre)) return false;
        for(int i=0;i<NRoles;++i){
          if(i<YawActiveFlag && !values.value("role"+QString::number(i)).isString()) return false;
          const auto key="limit"+QString::number(i);
          if(!values.contains(key)) continue;
          const auto limits=values.value(key).toArray();
          if(limits.size()!=2 || !limits[0].isDouble() || !limits[1].isDouble() ||
             limits[0].toDouble()>limits[1].toDouble()) return false;
        }
        return true;
      });
    profileControls(parameterLayout,&d,"turbine-parameters",QStringLiteral("机组参数组"),captureParameters,
      [&](const QJsonObject& values) {
        for(auto it=fields.cbegin();it!=fields.cend();++it)
          it.value()->setText(values.contains(it.key())?num(values.value(it.key()).toDouble()):QString());
        for(auto it=toggles.cbegin();it!=toggles.cend();++it)
          it.value().first->setChecked(values.value(it.key()).toBool(it.value().second));
        sectors->setCurrentText(QString::number(values.value("sectors").toInt(16)));
      }, [&](const QJsonObject& values) {
        for(auto it=values.begin();it!=values.end();++it) {
          if(toggles.contains(it.key())) { if(!it.value().isBool()) return false; }
          else if(it.key()=="sectors") {
            if(it.value()!=QJsonValue(16) && it.value()!=QJsonValue(24)) return false;
          } else if(!fields.contains(it.key()) || !it.value().isDouble()) return false;
        }
        return !values.isEmpty();
      });

    auto* theoryPage=new QWidget;
    auto* theoryLayout=new QVBoxLayout(theoryPage);
    auto* curveActions=new QHBoxLayout;
    auto* importCurve=new QPushButton(QStringLiteral("导入旧版单曲线 XLSX"));
    auto* exportCurve=new QPushButton(QStringLiteral("导出标准功率曲线 XLSX"));
    auto* curveModel=new QLabel;
    importCurve->setToolTip("兼容原有单曲线模板；多机型表请使用上方导入/更新曲线库");
    curveActions->addWidget(importCurve);curveActions->addWidget(exportCurve);curveActions->addStretch();
    theoryLayout->addLayout(curveActions);theoryLayout->addWidget(curveModel);
    auto* theory=new QPlainTextEdit;
    theoryLayout->addWidget(theory);
    pages->addTab(theoryPage,QStringLiteral("标准功率曲线"));
    auto editText=[](const QJsonArray& points) {
      QStringList lines;
      for(const auto point:points){
        const auto xy=point.toArray();
        lines << QString::number(xy[0].toDouble(),'g',17)+","+QString::number(xy[1].toDouble(),'g',17);
      }
      return lines.join('\n');
    };
    theory->setPlainText(editText(config.value("reference").toArray()));
    theory->setPlaceholderText(QStringLiteral("每行输入 风速,功率(kW)，按风速递增。留空使用机组参数估算。"));
    CurveSheet workbook;
    const auto stored=config.value("referenceWorkbook").toObject();
    workbook.header=stored.value("header").toInt(-1);
    workbook.wind=stored.value("wind").toInt(-1);
    workbook.power=stored.value("power").toInt(-1);
    for(const auto value:stored.value("rows").toArray()){
      QStringList row;
      for(const auto cell:value.toArray()) row<<cell.toString();
      workbook.rows.append(row);
    }
    auto showMetadata=[&]{
      QStringList metadata;
      for(int i=1;i<workbook.header && i<workbook.rows.size();++i)
        metadata<<workbook.rows[i].join(QStringLiteral("  |  "));
      curveModel->setText(metadata.join('\n'));
      curveModel->setVisible(!metadata.isEmpty());
    };
    showMetadata();
    auto readEditedCurve=[&] {
      CurveSheet sheet{{QStringList{"项目动态功率曲线"}, QStringList{"Turbine Type","Air Density (Kg/m3)","Turbulent Intensity"},
                        QStringList{"","",""}, QStringList{"Wind(m/s)","Power (kW)","Ct","Cp"}},3,0,1};
      for(auto line:theory->toPlainText().split('\n',Qt::SkipEmptyParts)){
        const auto fields=line.trimmed().split(QRegularExpression("[,，;\\s]+"),Qt::SkipEmptyParts);
        if(fields.isEmpty()) continue;
        if(fields.size()!=2) throw std::runtime_error("每行应填写风速和功率两个数值");
        sheet.rows.append(fields);
      }
      if(sheet.rows.size()>4){
        const auto points=curvePoints(sheet);
        if(workbook.header>=0 && curvePoints(workbook)==points) return workbook;
      }
      return sheet;
    };
    QJsonObject selectedCurve=config.value("referenceSelection").toObject();
    QJsonObject parameterAudit=config.value("parameterAutoFill").toObject();
    auto* parameterActions=new QHBoxLayout;auto* identifyParameters=new QPushButton("自动识别填充参数");auto* undoParameters=new QPushButton("撤销参数填充");undoParameters->setEnabled(false);
    parameterActions->addWidget(identifyParameters);parameterActions->addWidget(undoParameters);parameterActions->addStretch();parameterLayout->insertLayout(0,parameterActions);
    QMap<QString,QString> parameterBefore;QJsonObject auditBefore;
    connect(undoParameters,&QPushButton::clicked,&d,[&]{for(auto it=parameterBefore.begin();it!=parameterBefore.end();++it){fields[it.key()]->setText(it.value());fields[it.key()]->setStyleSheet({});fields[it.key()]->setToolTip({});}parameterAudit=auditBefore;undoParameters->setEnabled(false);});
    connect(identifyParameters,&QPushButton::clicked,&d,[&]{
      if(selectedCurve.isEmpty()){QMessageBox::information(&d,"参数识别","请先在标准功率曲线页应用当前机型曲线");return;}
      auto suggestions=BladeAuto::parameters(selectedCurve);
      QDialog review(&d);review.setWindowTitle("核对参数建议");review.resize(850,480);QVBoxLayout layout(&review);
      QLabel note("默认保留已填写值。蓝色为推断值或与现有值冲突，勾选后采用；曲线末尾零值不用于推断切出风速。");note.setWordWrap(true);layout.addWidget(&note);
      QTableWidget table(int(suggestions.size()),5);table.setHorizontalHeaderLabels({"采用","参数","当前值","建议值","依据"});layout.addWidget(&table);
      for(int row=0;row<int(suggestions.size());++row){
        const auto& v=suggestions[size_t(row)];auto* use=new QTableWidgetItem;use->setFlags(Qt::ItemIsEnabled|Qt::ItemIsUserCheckable);
        use->setCheckState(v.explicitValue&&fields[v.key]->text().trimmed().isEmpty()?Qt::Checked:Qt::Unchecked);table.setItem(row,0,use);
        const QMap<QString,QString> titles{{"rated","额定功率 kW"},{"diameter","叶轮直径 m"},{"rho","参考空气密度 kg/m³"},{"cutIn","切入风速 m/s"},{"ratedWind","额定风速 m/s"},{"cutOut","切出风速 m/s"}};
        const QStringList cells{titles.value(v.key,v.key),fields[v.key]->text(),num(v.value),v.reason};
        for(int col=0;col<4;++col){auto* item=new QTableWidgetItem(cells[col]);item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
          if(!v.explicitValue||(!fields[v.key]->text().isEmpty()&&fields[v.key]->text().toDouble()!=v.value))item->setForeground(QColor("#2878d0"));table.setItem(row,col+1,item);}
      }
      table.resizeColumnsToContents();
      QLabel unavailable("变比、额定转速、效率需要厂家资料。空气密度和切出风速只采用明确元信息；数据表中的估算或假设不自动认定为机组参数。");unavailable.setWordWrap(true);layout.addWidget(&unavailable);
      QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout.addWidget(&buttons);
      connect(&buttons,&QDialogButtonBox::accepted,&review,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&review,&QDialog::reject);
      if(review.exec()!=QDialog::Accepted)return;
      auto staged=captureParameters();QJsonObject values;
      for(int row=0;row<int(suggestions.size());++row)if(table.item(row,0)->checkState()==Qt::Checked){const auto& v=suggestions[size_t(row)];staged[v.key]=v.value;values[v.key]=v.value;}
      if(values.isEmpty())return;
      const double ci=staged.value("cutIn").toDouble(),rw=staged.value("ratedWind").toDouble(),co=staged.value("cutOut").toDouble();
      if((rw>0&&ci>=rw)||(co>0&&rw>=co)||(co>0&&ci>=co)){QMessageBox::warning(&d,"参数建议","切入、额定、切出风速顺序不合理，请分项核对后重试");return;}
      parameterBefore.clear();auditBefore=parameterAudit;
      for(auto it=values.begin();it!=values.end();++it){parameterBefore[it.key()]=fields[it.key()]->text();fields[it.key()]->setText(num(it.value().toDouble()));fields[it.key()]->setStyleSheet("color:#2878d0");fields[it.key()]->setToolTip("由标准曲线识别并经用户选用，请确认适用于当前机组");}
      parameterAudit=QJsonObject{{"curve",selectedCurve.value("id")},{"model",selectedCurve.value("model")},{"values",values}};undoParameters->setEnabled(true);
    });

    auto* curveLibrary=new BladeCurves::Picker([&](QJsonObject entry){
      selectedCurve=entry;
      CurveSheet chosen{{QStringList{"机型",entry["model"].toString()},QStringList{"厂家",entry["vendor"].toString()},
        QStringList{"来源",entry["source"].toString(),entry["status"].toString()},QStringList{"说明",entry["notes"].toString()},QStringList{"Wind(m/s)","Power (kW)"}},4,0,1};
      for(const auto& point:entry["points"].toArray()){const auto pair=point.toArray();chosen.rows.append(QStringList{QString::number(pair[0].toDouble(),'g',17),QString::number(pair[1].toDouble(),'g',17)});}
      workbook=chosen;theory->setPlainText(editText(entry["points"].toArray()));showMetadata();
      curveModel->setText(entry["vendor"].toString()+" / "+entry["model"].toString()+" / "+entry["hash"].toString().left(8)+"\n"+entry["status"].toString());
    },theoryPage);
    theoryLayout->insertWidget(0,curveLibrary);
    theory->setMaximumHeight(140);
    if(!selectedCurve.isEmpty())curveModel->setText("当前应用："+selectedCurve["model"].toString()+" / "+selectedCurve["hash"].toString().left(8));
    connect(importCurve,&QPushButton::clicked,&d,[&]{
      const auto path=QFileDialog::getOpenFileName(&d,QStringLiteral("导入标准功率曲线"),{},"Excel (*.xlsx)");
      if(path.isEmpty()) return;
      try {
        auto imported=readCurveSheet(path);
        const auto points=curvePoints(imported);
        selectedCurve={};workbook=std::move(imported);
        theory->setPlainText(editText(points));
        showMetadata();
      } catch(const std::exception& ex) { QMessageBox::warning(&d,d.windowTitle(),QString::fromUtf8(ex.what())); }
    });
    connect(exportCurve,&QPushButton::clicked,&d,[&]{
      try {
        const auto sheet=readEditedCurve();
        curvePoints(sheet);
        auto path=QFileDialog::getSaveFileName(&d,QStringLiteral("导出标准功率曲线"),"power-curve.xlsx","Excel (*.xlsx)");
        if(path.isEmpty()) return;
        if(!path.endsWith(".xlsx",Qt::CaseInsensitive)) path+=".xlsx";
        const auto bytes=writeCurveSheet(sheet);
        QSaveFile file(path);
        if(bytes.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
          throw std::runtime_error("无法写入标准功率曲线文件");
      } catch(const std::exception& ex) { QMessageBox::warning(&d,d.windowTitle(),QString::fromUtf8(ex.what())); }
    });
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout.addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    connect(use,&QPushButton::clicked,&d,[&]{if(library.contains(templateName->currentText())){
      config=library.value(templateName->currentText()).toObject();d.done(2);}});
    connect(buttons,&QDialogButtonBox::accepted,&d,[&]{
      auto next=config;
      auto invalid=[&](QString t){QMessageBox::warning(&d,d.windowTitle(),t);};
      next["m56_config"]=yawSettings->values();
      next["parameterAutoFill"]=parameterAudit;
      try {
        for(int i=0;i<NRoles;++i) next.remove("limit"+QString::number(i));
        for(const auto& key:fields.keys()) next.remove(key);
        for(const auto& values:{captureMapping(),captureParameters()})
          for(auto it=values.begin();it!=values.end();++it) next[it.key()]=it.value();
      } catch(const std::exception& ex) { invalid(QString::fromUtf8(ex.what())); return; }
      if(next.value("width").toDouble(.5)<=0 || next.value("efficiency").toDouble(1)<=0 ||
         next.value("efficiency").toDouble(1)>1 || next.value("degree").toInt(4)<4 ||next.value("degree").toInt(4)>6){
        invalid(QStringLiteral("请检查分箱宽度、效率和拟合阶数"));return;}
      if(next.value("torqueDegree").toInt(2)<2||next.value("torqueDegree").toInt(2)>3){
        invalid(QStringLiteral("转矩拟合支持二阶或三阶"));return;}
      for(const auto& key:{"rpmWidth","ratedTorque"})
        if(next.contains(key) && next.value(key).toDouble()<=0){
          invalid(QStringLiteral("转速分箱宽度和额定转矩须为正数或留空"));return;}
      if(next.value("torqueFitMin").toDouble()<0){invalid(QStringLiteral("拟合最低转速不能为负数"));return;}
      try {
        if(theory->toPlainText().trimmed().isEmpty()){
          next["reference"]=QJsonArray();
          next.remove("referenceWorkbook");
        } else {
          const auto sheet=readEditedCurve();
          next["reference"]=curvePoints(sheet);
          QJsonArray rows;
          for(const auto& row:sheet.rows) rows.append(QJsonArray::fromStringList(row));
          next["referenceWorkbook"]=QJsonObject{{"header",sheet.header},{"wind",sheet.wind},
                                                 {"power",sheet.power},{"rows",rows}};
        }
      } catch(const std::exception& ex) { invalid(QString::fromUtf8(ex.what())); return; }
      if(kind->currentIndex()==M56){
        auto pending=parameters();pending.rated=next.value("rated").toDouble(pending.rated);pending.cutIn=next.value("cutIn").toDouble(pending.cutIn);pending.ratedWind=next.value("ratedWind").toDouble(pending.ratedWind);pending.cutOut=next.value("cutOut").toDouble(pending.cutOut);pending.reference.clear();
        for(const auto& value:next.value("reference").toArray()){
          const auto pair=value.toArray();pending.reference.push_back({pair[0].toDouble(),pair[1].toDouble()});}
        try{BladeYaw::validate(BladeYawUI::config(yawSettings->values()),pending);}
        catch(const std::exception& e){invalid(QString::fromUtf8(e.what()));return;}
      }
      if(!selectedCurve.isEmpty()&&selectedCurve["points"].toArray()==next["reference"].toArray())next["referenceSelection"]=selectedCurve;
      else next.remove("referenceSelection");
      try{curveLibrary->commit();}catch(const std::exception& ex){invalid(QString::fromUtf8(ex.what()));return;}
      if(keep->isChecked()){
        auto name=templateName->currentText().trimmed();if(name.isEmpty()){invalid(QStringLiteral("请输入模板名"));return;}
        library[name]=next;saved.setValue("BladeScope/fitTemplates",QJsonDocument(library).toJson(QJsonDocument::Compact));
      }
      config=next;d.accept();
    });
    const auto old=config;
    int ret=d.exec();
    if(ret==2){if(settings())return true;config=old;return false;}
    if(ret==QDialog::Accepted){persist();refreshKinds();
      if(kind->currentIndex()==M56){dirty=true;status->setText(QStringLiteral("参数已修改，请点击获取数据"));}
      else reload();}
    else config=old;
    return ret==QDialog::Accepted;
  }
  void reload()
  {
    auto snap=std::make_shared<Snapshot>();snap->params=parameters();
    if(!workspaceContext.isEmpty())snap->params.start=workspaceContext.contains("start")?workspaceContext.value("start").toDouble():-std::numeric_limits<double>::infinity();
    if(!workspaceContext.isEmpty())snap->params.end=workspaceContext.contains("end")?workspaceContext.value("end").toDouble():std::numeric_limits<double>::infinity();
    if(workspaceContext.contains("tolerance"))snap->params.tolerance=workspaceContext.value("tolerance").toDouble();
    snap->yawConfig=config.value("m56_config").toObject();snap->analysisConfig=config;
    auto channels=std::make_shared<Channels>();const auto names=available();
    const auto aliases=qApp->property("bladeScopeTagAliases").toMap();
    const int ticket=++loadGeneration;
    ++generation;
    if(stop)stop->store(true);
    dirty=false;
    setProperty("bladeFitResultsReady",false);active.reset();current.reset();comparisons.clear();stats.clear();report.clear();clearPlot();plot->replot();
    status->setText(QStringLiteral("正在准备测点…"));
    struct CopyState {std::vector<std::string> names;int role=0;size_t offset=0;};
    auto copying=std::make_shared<CopyState>();
    for(int i=0;i<NRoles;++i)copying->names.push_back(resolve(i,names,aliases).toStdString());
    const auto meta=qApp->property("bladeScopeSourceLabels").toMap();
    const auto yawName=QString::fromStdString(copying->names[Yaw]);
    const auto yawMeta=meta.value(yawName).toMap();
    if(absoluteYawBinding(yawName,QString::fromStdString(copying->names[Direction]),yawMeta))
      snap->yawInputError="对风角关联到了绝对风向，请选择带符号对风角；金风可核对 WYAW.Wdir.Ra.F32";
    if(yawName.isEmpty()&&!copying->names[Direction].empty()&&copying->names[Direction]==copying->names[NacelleHeading])
      snap->yawInputError="绝对风向和机舱方位须来自两个不同测点";
    std::vector<int> inputs{Wind,Power};
    if(yawName.isEmpty()){inputs.push_back(Direction);inputs.push_back(NacelleHeading);}else inputs.push_back(Yaw);
    bool stats=false,recording=false;
    for(int role:inputs){
      const auto m=meta.value(QString::fromStdString(copying->names[role])).toMap();
      const QString type=m.value("kind").toString();
      stats|=type=="statistic";recording|=type=="recording";
      if(type=="action"||type=="event"||type=="snapshot"||type=="counter")snap->yawInputError="事件、快照或计数测点不能作为 M56 连续输入";
    }
    if(stats&&recording)snap->yawInputError="统计量与瞬时录波混用，请分别选取同类输入分析";
    if(workspaceContext.value("filterEnabled").toBool(true))for(const auto& v:workspaceContext.value("conditions").toArray()){
      const auto f=v.toObject();if(!f.value("enabled").toBool(true))continue;
      snap->params.workspaceFilters.push_back({std::make_shared<Points>(),f.value("operation").toInt(),f.value("threshold").toDouble()});
      copying->names.push_back(f.value("channel").toString().toStdString());
    }
    auto* timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this,ticket,timer,copying,channels,snap]{
      if(ticket!=loadGeneration){timer->stop();timer->deleteLater();return;}
      QElapsedTimer clock;clock.start();
      while(copying->role<int(copying->names.size()) && clock.elapsed()<5){
        int i=copying->role;const auto it=source.numeric.find(copying->names[i]);
        if(it==source.numeric.end()){++copying->role;copying->offset=0;continue;}
        const auto& curve=it->second;auto& data=i<NRoles?(*channels)[i]:*snap->params.workspaceFilters[size_t(i-NRoles)].samples;
        if(!copying->offset)data.reserve(curve.size());
        const size_t end=std::min<size_t>(curve.size(),copying->offset+8192);
        for(;copying->offset<end;++copying->offset){auto pt=curve.at(copying->offset);
          if(std::isfinite(pt.x)||kind->currentIndex()==M56)data.push_back({pt.x,pt.y});}
        if(copying->offset>=curve.size()){++copying->role;copying->offset=0;}
      }
      if(copying->role==int(copying->names.size())){
        timer->stop();timer->deleteLater();snap->channels=channels;snap->name=QStringLiteral("当前数据");
        current=snap;undoStack.clear();refreshKinds();calculate();
      }
    });
    timer->start(0);
  }
  void clearPlot()
  {
    if(emptyHint){emptyHint->setText(QStringLiteral("请关联测点并点击「获取数据」"));emptyHint->show();}
    if(yawZero){delete yawZero;yawZero=nullptr;}
    layers.clear();
    plot->removeAllCurves();
    // PlotDataMapRef::clear() leaves scatter_xy intact in PlotJuggler 3.17.0.
    shown.scatter_xy.clear();
    QMetaObject::invokeMethod(plot,"setModeXY",Qt::DirectConnection,Q_ARG(bool,true));
  }
  void calculateYaw()
  {
    const auto ticket=++generation;if(stop)stop->store(true);
    stop=std::make_shared<std::atomic_bool>(false);auto cancel=stop;
    active.reset();yawActive.reset();setProperty("bladeFitResultsReady",false);
    displayKind=M56;clearPlot();plot->replot();yawDifference->hide();
    if(!current){status->setText("请关联测点并获取数据");return;}
    if(dirty){status->setText("参数已修改，请点击获取数据");return;}
    const auto snapshot=current;
    if(!snapshot->yawInputError.isEmpty()){status->setText(snapshot->yawInputError);if(emptyHint)emptyHint->setText(snapshot->yawInputError);return;}
    auto receive=[this,ticket,snapshot](std::shared_ptr<const BladeYaw::Result> result,QString error){
      if(ticket!=generation)return;
      if(!result){status->setText(error);return;}
      snapshot->yawResult=result;yawActive=result;selectedYawBin=-1;
      for(int i:{3,4}){yawTable[i]->clear();yawTable[i]->setRowCount(0);}
      {QSignalBlocker block(yawWind);yawWind->clear();yawWind->addItem("全部风速段",-1);
        const auto& c=result->config;
        for(int i=0;i<BladeYaw::binCount(c.windLow,c.windHigh,c.windStep);++i)yawWind->addItem(BladeYawUI::windRange(c,i)+" m/s",i);}
      renderYaw();setProperty("bladeFitResultsReady",true);
    };
    if(snapshot->yawResult){receive(snapshot->yawResult,{});return;}
    setProperty("m56CoreComputations",property("m56CoreComputations").toInt()+1);
    status->setText("正在清洗样本、构建基线和配对…");
    BladeTrend::background<std::shared_ptr<const BladeYaw::Result>>(this,[snapshot,cancel]{
      return std::make_shared<const BladeYaw::Result>(BladeYaw::analyze(*snapshot->channels,snapshot->params,
        BladeYawUI::config(snapshot->yawConfig),snapshot->excluded,[](double t){
          return QDateTime::fromSecsSinceEpoch(qint64(std::floor(t))).date().toJulianDay();
        },cancel.get()));
    },receive);
  }
  void fillYawTable(QTableWidget* table,const QVector<QStringList>& rows)
  {
    QSignalBlocker block(table);table->clear();table->setColumnCount(rows.isEmpty()?0:rows.front().size());
    table->setRowCount(std::max(0,rows.size()-1));if(rows.isEmpty())return;
    table->setHorizontalHeaderLabels(rows.front());
    for(int i=1;i<rows.size();++i)for(int j=0;j<rows[i].size();++j)table->setItem(i-1,j,new QTableWidgetItem(rows[i][j]));
    table->resizeColumnsToContents();
  }
  QVector<QStringList> yawMetadata() const
  {
    QVector<QStringList> rows{{"元信息","值"},{"版本","3.17.0.37"},{"共享左栏条件",QString::fromUtf8(QJsonDocument(workspaceContext).toJson(QJsonDocument::Compact))},{"当前视图",yawView->currentText()},
      {"残差显示单位",yawUnit->currentText()},{"配对指标单位","kW"},{"风速段",yawWind->currentText()}};
    if(!yawActive)return rows;
    const auto& r=*yawActive;const auto& c=r.config;
    rows.append({"基线来源",c.baselineMode?"标准曲线参考":"实测零附近角度基线"});
    rows.append({"风向缺测记录",QString::number(qulonglong(r.missingDirection))});
    rows.append({"风向复核说明","各扇区采用全部方向的共同风速权重和零附近基线；缺少共同风速覆盖时只保留实测趋势"});
    rows.append({"角度来源",r.derivedAngle?"来流绝对风向减机舱方位（同基准）":"直接读取有符号对风角，正方向以测点定义为准"});
    rows.append({"最大匹配时差（功率／角度，s）",num(r.maxPowerLag)+" / "+num(r.maxAngleLag)});
    rows.append({"达到降额功率指令的剔除数",QString::number(qulonglong(r.setpointLimited))});
    rows.append({"桨距角筛选",c.pitchFilter?num(c.pitchLow)+"～"+num(c.pitchHigh)+"°（包含边界）":"关闭"});
    rows.append({"桨距筛选后保留比例",r.input?num(100.*r.accepted/r.input)+"%（包含其他筛选）":"无输入"});
    rows.append({"桨距筛选范围放宽复核",c.pitchFilter?QString("上下各放宽0.25°；保留 %1 条").arg(qulonglong(r.relaxedAccepted)):"未启用"});
    rows.append({"稳态识别",c.steady?"已启用：60秒窗口，保留至少45秒覆盖；风速SD≤0.5m/s，桨距SD≤1°，转速及功率相对SD≤5%":"未启用"});
    rows.append({"峰值分析排除的非稳态记录",QString::number(qulonglong(r.unstable))});
    rows.append({"其中缺少桨距或转速",QString::number(qulonglong(r.steadyMissing))});
    rows.append({"配对方式",c.mirror?"镜像配对":"非对称区间比较"});
    rows.append({"数据起始时间",std::isfinite(r.first)?QDateTime::fromSecsSinceEpoch(qint64(r.first)).toString(Qt::ISODate):QString()});
    rows.append({"数据结束时间",std::isfinite(r.last)?QDateTime::fromSecsSinceEpoch(qint64(r.last)).toString(Qt::ISODate):QString()});
    rows.append({"日期与时区",QString::fromUtf8(QTimeZone::systemTimeZoneId())});
    rows.append({"有效日期数",QString::number(qulonglong(r.days.size()))});
    rows.append({"数据跨度秒（包含记录空档）",num(r.last-r.first)});
    rows.append({"输入样本",QString::number(qulonglong(r.input))});
    rows.append({"有效样本",QString::number(qulonglong(r.accepted))});
    rows.append({"百分比残差不可用",QString::number(qulonglong(r.excludedPercent))});
    rows.append({"基线缺失",QString::number(qulonglong(r.missingBaseline))});
    rows.append({"基线样本不足",QString::number(qulonglong(r.sparseBaseline))});
    rows.append({"零角度未配对",QString::number(qulonglong(r.zeroAngle))});
    rows.append({"配对角度范围外",QString::number(qulonglong(r.outsidePairs))});
    rows.append({"未配对样本",QString::number(qulonglong(r.unmatched))});
    for(int i=0;i<BladeYaw::RejectionCount;++i)rows.append({QString::fromUtf8(BladeYaw::reasonName(i)),QString::number(qulonglong(r.rejected[i]))});
    for(const auto& warning:r.unavailable)rows.append({"筛选提示",QString::fromStdString(warning)});
    rows.append({"运行状态筛选",r.filters.filterState?QString::number(r.filters.normal):"未启用"});
    rows.append({"故障/限功率/启停筛选",r.filters.rejectFlags?"已启用（仅已关联标志）":"未启用"});
    rows.append({"M56 参数",QString::fromUtf8(QJsonDocument(current->yawConfig).toJson(QJsonDocument::Compact))});
    rows.append({"测点映射、范围和公共参数",QString::fromUtf8(QJsonDocument(current->analysisConfig).toJson(QJsonDocument::Compact))});
    rows.append({"解释","SCADA 结果用于筛查；连续样本存在相关性；功率差不是校准角度；同箱仍可能有风速差"});
    return rows;
  }
  void renderYawPeak()
  {
    const auto& r=*yawActive;const int sector=yawSector->currentIndex();
    const auto& peak=sector==0?r.peak:sector==9?r.customPeak:r.sectorPeaks[sector-1];const auto& c=r.config;
    const int band=yawWind->currentData().toInt();bool pct=yawUnit->currentIndex()==1;
    bool available=false;
    for(const auto& b:peak.bands)if(band<0||b.index==band)
      for(const auto& a:b.bins)available|=std::isfinite(a.relative);
    const bool fallback=pct&&!available;
    if(fallback){QSignalBlocker block(yawUnit);yawUnit->setCurrentIndex(0);pct=false;}
    QString detail;int lastConfirmed=-2;
    Point lastPeak{};
    QVector<QPointF> trend;
    auto flushTrend=[&]{
      if(trend.isEmpty())return;
      auto* curve=new QwtPlotCurve;curve->setSamples(trend);curve->setPen(QPen(Qt::black,1.5,Qt::DashLine));
      curve->setSymbol(new QwtSymbol(QwtSymbol::XCross,QBrush(),QPen(Qt::black),QSize(7,7)));
      curve->attach(yawDifference->qwtPlot());yawDiffCurves.push_back(curve);trend.clear();
    };
    yawQualityRows=yawMetadata();
    yawQualityRows.append({"来流风向扇区",yawSector->currentText()});
    yawQualityRows.append({"自定义范围（顺时针，半开区间）",num(c.sectorStart)+" → "+num(c.sectorEnd)});
    yawQualityRows.append({"限功率过滤",!r.filters.rejectFlags?"已关闭":QString("已按关联标志筛除 %1 条；未关联标志见数据质量").arg(qulonglong(r.rejected[BladeYaw::Curtailment]))});
    yawQualityRows.append({"曲线状态",QString::fromStdString(peak.outcome)});
    yawQualityRows.append({"用于分箱的原始记录",QString::number(qulonglong(peak.used))});
    yawQualityRows.append({"有效时间桶",QString::number(qulonglong(peak.timeBuckets))});
    yawQualityRows.append({"检测采样间隔 s",num(peak.cadence)});
    yawQualityRows.append({"时间归并间隔 s",num(peak.quantum)});
    yawQualityRows.append({"记录间断档（不补点）",QString::number(qulonglong(peak.gaps))});
    yawQualityRows.append({"重复或非递增时间记录",QString::number(qulonglong(peak.duplicateTimes))});
    yawQualityRows.append({"当前机组运行范围外交集记录",QString::number(qulonglong(peak.outside))});
    yawQualityRows.append({"实际分析风速范围 m/s",num(peak.low)+"～"+num(peak.high)});
    yawQualityRows.append({"解释","kW 为实测均值；相对变化和拟合按零附近基线的 0.1 m/s 风速分布加权。单风速段浅色点为实测值，实线为匹配均值。空心圆为待复核候选，黑叉通过分段与半箱复核。"});
    yawPeakRows={{"风速 (m/s)","原始记录","有效时间桶","日期数","候选角度 °","拟合峰值功率 kW","提示","零附近基线 kW","局部 R²","分段复核最大角差 °","cos³复核角 °","半箱平移峰位 °","有效覆盖 s","连续片段数","桨距范围敏感性角差 °"}};
    yawPeakBinRows={{"风速 (m/s)","角度段 (°)","平均角度 °","原始记录","有效时间桶","平均风速 m/s","平均功率 kW","功率SD kW","提示","同风速平均功率 kW","相对零度变化 %","MAD标记时间桶（保留）"}};
    plot->qwtPlot()->setAxisTitle(QwtPlot::xBottom,"带符号对风角度 (°)");
    plot->qwtPlot()->setAxisTitle(QwtPlot::yLeft,pct?"相对零度变化 (%)":band<0?"实测平均功率 (kW)":"原始与同风速平均功率 (kW)");
    for(const auto& b:peak.bands){if(band>=0&&b.index!=band)continue;
      const auto wind=BladeYawUI::range(b.low,b.high);
      yawPeakRows.append({wind,QString::number(qulonglong(b.samples)),QString::number(qulonglong(b.blocks)),QString::number(qulonglong(b.groups)),
        b.valid?num(b.peak):QString(),b.valid?num(b.peakPower):QString(),QString::fromStdString(BladeYawPeak::state(b)+"；"+b.reason),num(b.baseline),num(b.rSquared),num(b.timeCheck),num(b.cosinePeak),num(b.shiftedPeak),num(b.coveredSeconds),QString::number(qulonglong(b.segments)),num(b.pitchShift)});
      if(band>=0)detail=QString::fromStdString(b.reason);
      const auto color=QColor::fromHsv((b.index*67+28)%360,180,180);Points segment,dots,sparse,rawDots;int previous=-2,part=0;
      auto flush=[&]{if(segment.empty())return;++part;layer(part==1?wind+" m/s":wind+QString(" m/s #%1").arg(part),segment,1,color,QwtPlotCurve::Lines,false,1);if(part>1&&!layers.empty())layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);segment.clear();};
      for(const auto& a:b.bins){const double lo=c.angleLow+a.index*c.angleStep,hi=std::min(c.angleHigh,lo+c.angleStep);
        yawPeakBinRows.append({wind,BladeYawUI::range(lo,hi),num(a.angle),QString::number(qulonglong(a.samples)),QString::number(qulonglong(a.blocks)),num(a.wind),num(a.power),num(a.sd),a.blocks<3?"样本较少":std::isfinite(a.matched)?"已匹配风速":"共同风速覆盖不足",num(a.matched),num(a.relative),QString::number(qulonglong(a.flagged))});
        if(!pct&&band>=0)rawDots.push_back({a.angle,a.power});
        const double y=pct?a.relative:band>=0?a.matched:a.power;
        if(!std::isfinite(y)){flush();previous=-2;continue;}
        if(a.index!=previous+1||a.blocks<3)flush();
        if(a.blocks>=3){segment.push_back({a.angle,y});dots.push_back({a.angle,y});previous=a.index;}
        else{sparse.push_back({a.angle,y});previous=-2;}
      }flush();
      layer("实测均值 "+wind,rawDots,1,color.lighter(160),QwtPlotCurve::Dots,false,1);
      layer("分箱点 "+wind+" m/s",dots,1,color,QwtPlotCurve::Dots,false,1);
      if(part&&!dots.empty())layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);
      layer("少样本 "+wind+" m/s",sparse,1,color.lighter(170),QwtPlotCurve::Dots,false,1);
      if((part||!dots.empty())&&!sparse.empty())layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);
      if(b.valid&&(!pct||b.baseline>c.minBaselinePower)){
        auto project=[&](double x){return pct?100*(x/b.baseline-1):x;};
        Points fitted=b.fitted;for(auto& pt:fitted)pt.y=project(pt.y);
        layer("局部拟合 "+wind+" m/s",fitted,3,color,QwtPlotCurve::Lines,false,1);
        layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);
        Point pt{b.peak,project(b.peakPower)};
        layer("候选峰值 "+wind+" m/s",{pt},3,Qt::black,QwtPlotCurve::Dots,false,1);
        layers.back().first->setStyle(QwtPlotCurve::NoCurve);
        layers.back().first->setSymbol(new QwtSymbol(b.repeated?QwtSymbol::XCross:QwtSymbol::Ellipse,QBrush(Qt::NoBrush),QPen(b.repeated?QColor(Qt::black):color,2),QSize(9,9)));
        layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);
        if(b.repeated&&band<0){
          if(b.index==lastConfirmed+1){
            layer("复核峰位 "+wind,{lastPeak,pt},3,Qt::black,QwtPlotCurve::Lines,false,1);
            layers.back().first->setPen(QPen(Qt::black,1.5,Qt::DashLine));
            layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);
          }else flushTrend();
          trend.append(QPointF((b.low+b.high)/2,b.peak));lastConfirmed=b.index;lastPeak=pt;
        }
      }
    }
    flushTrend();
    if(!yawDiffCurves.empty()){
      yawDifference->show();yawDifference->qwtPlot()->setAxisTitle(QwtPlot::xBottom,"风速 (m/s)");
      yawDifference->qwtPlot()->setAxisTitle(QwtPlot::yLeft,"复核候选角 (°)");
      yawDifference->qwtPlot()->setAxisAutoScale(QwtPlot::xBottom);yawDifference->qwtPlot()->setAxisAutoScale(QwtPlot::yLeft);yawDifference->replot();
    }
    yawZero=new QwtPlotMarker;yawZero->setLineStyle(QwtPlotMarker::VLine);yawZero->setXValue(0);
    yawZero->setLinePen(QPen(Qt::darkGray,1,Qt::DashLine));yawZero->setItemAttribute(QwtPlotItem::AutoScale,false);
    yawZero->setItemAttribute(QwtPlotItem::Legend,false);yawZero->attach(plot->qwtPlot());
    if(sector==0){
      yawPeakRows[0].append("来流方向");
      for(int row=1;row<yawPeakRows.size();++row)yawPeakRows[row].append("全部方向");
      for(int k=0;k<8;++k){
        const auto& result=r.sectorPeaks[k];
        for(const auto& b:result.bands)yawPeakRows.append({BladeYawUI::range(b.low,b.high),QString::number(qulonglong(b.samples)),QString::number(qulonglong(b.blocks)),QString::number(qulonglong(b.groups)),
          b.valid?num(b.peak):QString(),b.valid?num(b.peakPower):QString(),QString::fromStdString(BladeYawPeak::state(b)+"；"+b.reason),num(b.baseline),num(b.rSquared),num(b.timeCheck),num(b.cosinePeak),num(b.shiftedPeak),num(b.coveredSeconds),QString::number(qulonglong(b.segments)),num(b.pitchShift),yawSector->itemText(k+1)});
      }
    }
    fillYawTable(yawTable[3],yawPeakRows);fillYawTable(yawTable[4],yawPeakBinRows);fillYawTable(yawTable[2],yawQualityRows);
    if(sector>0&&current->channels->at(Direction).empty()&&emptyHint){
      emptyHint->setText("风向扇区复核需要在测点关联中配置绝对风向");emptyHint->show();
    }
    if((peak.bands.empty()||layers.empty())&&emptyHint){emptyHint->setText(sector>0&&current->channels->at(Direction).empty()?"请先关联绝对风向测点":peak.bands.empty()?(peak.outcome.empty()?QString("所选来流方向无有效数据"):QString::fromStdString(peak.outcome)):QString("所选风速段无有效分箱"));emptyHint->show();}
    plot->zoomOut(false);plot->replot();
    status->setText(QString("有效记录 %1，时间桶 %2；%3。%4").arg(qulonglong(peak.used)).arg(qulonglong(peak.timeBuckets))
      .arg(fallback?"零附近基线过低或共同风速覆盖不足，已显示 kW":detail.isEmpty()?QString::fromStdString(peak.outcome):detail,dirty?"参数已修改，请重新获取数据":"浅色点表示样本较少；拟合角度只作参考"));
  }
  void renderYaw()
  {
    if(!yawActive)return;
    const auto& r=*yawActive;const auto& c=r.config;const int band=yawWind->currentData().toInt();
    const bool pair=yawView->currentIndex()==1,pct=yawUnit->currentIndex()==1;
    clearPlot();if(emptyHint)emptyHint->hide();for(auto* curve:yawDiffCurves){curve->detach();delete curve;}yawDiffCurves.clear();
    yawDifference->removeAllCurves();yawDifferenceData.scatter_xy.clear();
    yawDifference->setVisible(pair);yawUnit->setEnabled(!pair);select->setEnabled(false);yawSpread->setEnabled(!pair);
    yawSector->setVisible(yawView->currentIndex()==2);
    yawSpread->setVisible(yawView->currentIndex()!=2);yawSpread->setText("±1 SD");
    const auto aggregate=BladeYaw::aggregate(r,band);
    yawQualityRows=yawMetadata();
    yawQualityRows.append({"当前加权功率差 kW",aggregate.weight?num(aggregate.delta):QString()});
    yawQualityRows.append({"当前加权平均风速差 m/s",aggregate.weight?num(aggregate.windDelta):QString()});
    yawQualityRows.append({"当前配对覆盖率",num(aggregate.coverage)});
    yawQualityRows.append({"当前描述结果",QString::fromStdString(aggregate.outcome)});
    yawPairRows={{"日期","风速 (m/s)","正侧角度 (°)","负侧角度 (°)","正侧样本","负侧样本","正侧风速","负侧风速","正侧功率 kW","负侧功率 kW","正侧标准差","负侧标准差","功率差 kW","共同权重","残差差 kW","相对残差差 百分点","有效原因"}};
    for(const auto& cell:r.cells){
      if(band>=0&&cell.windBin!=band)continue;const auto ranges=BladeYawUI::pairRange(c,cell.pairBin);
      const auto& a=cell.positive;const auto& b=cell.negative;
      yawPairRows.append({cell.day?QDate::fromJulianDay(cell.day).toString(Qt::ISODate):QString("整个窗口"),BladeYawUI::windRange(c,cell.windBin),ranges[0],ranges[1],
        QString::number(qulonglong(a.power.n)),QString::number(qulonglong(b.power.n)),a.wind.n?num(a.wind.y):QString(),b.wind.n?num(b.wind.y):QString(),
        a.power.n?num(a.power.y):QString(),b.power.n?num(b.power.y):QString(),a.power.n?num(a.power.sd()):QString(),b.power.n?num(b.power.sd()):QString(),
        cell.weight?num(a.power.y-b.power.y):QString(),QString::number(qulonglong(cell.weight)),
        a.residual.n==a.power.n&&b.residual.n==b.power.n&&cell.weight?num(a.residual.y-b.residual.y):QString(),
        a.percent.n==a.power.n&&b.percent.n==b.power.n&&cell.weight?num(a.percent.y-b.percent.y):QString(),QString::fromStdString(cell.reason)});
    }
    yawBinRows={{"日期","风速 (m/s)","角度 (°)","样本","平均功率 kW","残差样本","平均残差 kW","残差标准差 kW","百分比样本","平均残差 %","百分比标准差","有效原因"}};
    for(const auto& bin:r.bins){
      if(band>=0&&bin.windBin!=band)continue;const auto& s=bin.stats;
      const double lo=c.angleLow+bin.angleBin*c.angleStep,hi=std::min(c.angleHigh,lo+c.angleStep);
      yawBinRows.append({bin.day?QDate::fromJulianDay(bin.day).toString(Qt::ISODate):QString("整个窗口"),BladeYawUI::windRange(c,bin.windBin),BladeYawUI::range(lo,hi),
        QString::number(qulonglong(s.power.n)),num(s.power.y),QString::number(qulonglong(s.residual.n)),s.residual.n?num(s.residual.y):QString(),
        s.residual.n?num(s.residual.sd()):QString(),QString::number(qulonglong(s.percent.n)),s.percent.n?num(s.percent.y):QString(),s.percent.n?num(s.percent.sd()):QString(),
        s.residual.n<size_t(c.minSamples)?"基线缺失或残差样本不足":"有效"});
    }
    fillYawTable(yawTable[0],yawPairRows);fillYawTable(yawTable[1],yawBinRows);
    if(yawView->currentIndex()==2){renderYawPeak();return;}
    if(pair){
      plot->qwtPlot()->setAxisTitle(QwtPlot::xBottom,"配对子箱（正侧角度中点，°）");plot->qwtPlot()->setAxisTitle(QwtPlot::yLeft,"同权重平均功率 (kW)");
      Points positive,negative,difference;
      const int count=BladeYaw::binCount(c.positiveLow,c.positiveHigh,c.pairStep,true);
      for(int i=0;i<count;++i){const auto a=BladeYaw::aggregate(r,band,i);if(!a.weight)continue;
        const double x=c.positiveLow+(i+.5)*c.pairStep;
        positive.push_back({x,a.positive});negative.push_back({x,a.negative});difference.push_back({x,a.delta});}
      layer("正侧",positive,1,QColor("#2878b5"),QwtPlotCurve::Dots);layer("负侧",negative,1,QColor("#dc8b22"),QwtPlotCurve::Dots);
      auto addDifference=[&](QString name,const Points& points,QColor color,QwtPlotCurve::CurveStyle style){
        if(points.empty())return;auto& data=yawDifferenceData.addScatterXY(name.toStdString())->second;
        for(const auto& pt:points)data.pushBack({pt.x,pt.y});
        auto* curve=new QwtPlotCurve(name);curve->setSamples(QVector<QPointF>());curve->setPen(QPen(color,2));
        QVector<QPointF> values;for(auto pt:points)values.append(QPointF(pt.x,pt.y));curve->setSamples(values);curve->setStyle(style);curve->attach(yawDifference->qwtPlot());yawDiffCurves.push_back(curve);
      };
      addDifference("正侧 − 负侧",difference,QColor("#9854a5"),QwtPlotCurve::Sticks);
      addDifference("零功率差",{{c.positiveLow,0},{c.positiveHigh,0}},QColor("#888888"),QwtPlotCurve::Lines);
      yawDifference->qwtPlot()->setAxisTitle(QwtPlot::xBottom,"正侧配对子箱中点 (°)");yawDifference->qwtPlot()->setAxisTitle(QwtPlot::yLeft,"功率差 (kW)");
      yawDifference->qwtPlot()->setAxisAutoScale(QwtPlot::xBottom);yawDifference->qwtPlot()->setAxisAutoScale(QwtPlot::yLeft);yawDifference->replot();
    }else{
      plot->qwtPlot()->setAxisTitle(QwtPlot::xBottom,"带符号对风角度 (°)");plot->qwtPlot()->setAxisTitle(QwtPlot::yLeft,pct?"功率残差 (%)":"功率残差 (kW)");
      Points scatter;for(auto i:r.display){const auto& s=r.samples[i];if(band>=0&&s.windBin!=band)continue;
        const double value=pct?s.percent:s.residual;if(std::isfinite(value))scatter.push_back({s.angle,value});}
      layer("残差样本（显示抽稀）",scatter,2,QColor("#709fc4"),QwtPlotCurve::Dots);
      // Equal cell weights for means across dates/wind bands prevent group-count imbalance.
      std::map<int,Points> means;
      for(const auto& bin:r.bins){if(band>=0&&bin.windBin!=band)continue;const auto& b=pct?bin.stats.percent:bin.stats.residual;
        if(b.n<size_t(c.minSamples))continue;means[bin.windBin].push_back({bin.stats.angle.y,b.y});}
      for(const auto& entry:means)layer("分箱均值 "+BladeYawUI::windRange(c,entry.first)+" m/s",entry.second,1,QColor::fromHsv((entry.first*67+28)%360,180,180),QwtPlotCurve::Dots);
      if(yawSpread->isChecked()){
        size_t count=0;
        for(const auto& bin:r.bins){if(band>=0&&bin.windBin!=band)continue;
          const auto& b=pct?bin.stats.percent:bin.stats.residual;
          if(b.n<size_t(c.minSamples))continue;
          if(++count>1000)break;
          layer(QString("离散度 %1").arg(qulonglong(count)),{{bin.stats.angle.y,b.y-b.sd()},{bin.stats.angle.y,b.y+b.sd()}},1,QColor("#9da6af"));
          layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);
        }
      }
      layer("零残差",{{c.angleLow,0},{c.angleHigh,0}},0,QColor("#888888"));
    }
    if(selectedYawBin>=0){const double x=pair?c.positiveLow+(selectedYawBin+.5)*c.pairStep:c.angleLow+(selectedYawBin+.5)*c.angleStep;
      layer("选中角度",{{x,0}},0,QColor("#da368e"),QwtPlotCurve::Dots);}
    plot->zoomOut(false);plot->replot();
    if(pair){auto rect=yawDifference->currentBoundingRect();const auto upper=plot->currentBoundingRect();
      rect.setLeft(upper.left());rect.setRight(upper.right());yawDifference->setZoomRectangle(rect,false);yawDifference->replot();}
    fillYawTable(yawTable[0],yawPairRows);fillYawTable(yawTable[1],yawBinRows);fillYawTable(yawTable[2],yawQualityRows);
    status->setText(QString("有效 %1 / %2　配对覆盖 %3%　功率差 %4 kW　风速差 %5 m/s　%6%7\n基线不足 %8，百分比不可用 %9；%10。结果用于筛查，连续样本存在相关性。")
      .arg(qulonglong(r.accepted)).arg(qulonglong(r.input)).arg(num(100*aggregate.coverage))
      .arg(aggregate.weight?num(aggregate.delta):"—",aggregate.weight?num(aggregate.windDelta):"—",QString::fromStdString(aggregate.outcome),dirty?"；参数已修改，请获取数据":"")
      .arg(qulonglong(r.missingBaseline+r.sparseBaseline)).arg(qulonglong(r.excludedPercent))
      .arg(c.mirror?"镜像配对":"非对称区间比较"));
  }
  void calculate()
  {
    const int selectedKind=kind->currentIndex();
    const bool pitchMode=selectedKind==M57;
    pitchPanel->setVisible(pitchMode);plotSplit->setVisible(!pitchMode);fitTools->setVisible(!pitchMode);fitOutput->setVisible(!pitchMode);
    if(pitchMode){
      ++generation;if(stop)stop->store(true);active.reset();yawActive.reset();yawControls->hide();yawTables->hide();
      if(current)pitchPanel->run(current->channels,current->params);return;
    }
    {QSignalBlocker block(torqueOutput);torqueOutput->setVisible(selectedKind==M33||selectedKind==M34);
      torqueOutput->setCurrentIndex(config.value(selectedKind==M33?"m33OutputUnit":"m34OutputUnit").toInt(selectedKind==M33?NewtonMetre:Percent));}
    const bool yawMode=kind->currentIndex()==M56;
    yawControls->setVisible(yawMode);yawExpand->setVisible(yawMode);
    if(!yawMode){yawDifference->hide();yawTables->hide();select->setEnabled(true);}
    if(yawMode){calculateYaw();return;}
    const int k=kind->currentIndex();const auto ticket=++generation;
    if(stop)stop->store(true);
    stop=std::make_shared<std::atomic_bool>(false);auto cancel=stop;
    setProperty("bladeFitResultsReady",false);active.reset();comparisons.clear();stats.clear();report.clear();clearPlot();plot->replot();
    if(!current||k<0)return;
    status->setText(QStringLiteral("正在计算…"));
    struct Task {std::shared_ptr<Snapshot> snapshot;std::shared_ptr<const Result> cached;Masks mask;};
    std::vector<Task> tasks;
    auto add=[&](const std::shared_ptr<Snapshot>& s){
      const auto it=s->cache.find(k);tasks.push_back({s,it==s->cache.end()?nullptr:it->second,s->excluded});};
    add(current);
    for(auto* a:compareMenu->actions()) if(a->isCheckable()&&a->isChecked()){
      int i=a->data().toInt();if(i>=0&&size_t(i)<pool.size())add(pool[i]);}
    using Answer=std::vector<std::pair<std::shared_ptr<const Result>,QString>>;
    auto receive=[this,k,ticket,tasks](Answer results,QString error){
      if(ticket!=generation)return;
      if(!error.isEmpty()||results.empty()||!results[0].first){
        status->setText(error.isEmpty()&&!results.empty()?results[0].second:error);return;
      }
      QStringList omitted;
      for(size_t i=0;i<results.size();++i){
        if(!results[i].first){omitted<<tasks[i].snapshot->name+" ("+results[i].second+")";continue;}
        auto& cache=tasks[i].snapshot->cache;
        if(cache.size()>=3 && !cache.count(k))cache.erase(cache.begin());
        cache[k]=results[i].first;
        if(!i)active=results[i].first;
        else comparisons.emplace_back(tasks[i].snapshot->name,results[i].first);
      }
      displayKind=k;render();
      if(!omitted.isEmpty())status->setText(status->text()+QStringLiteral("；未参与比较：")+omitted.join(", "));
    };
    const bool ready=std::all_of(tasks.begin(),tasks.end(),[](const Task& t){return bool(t.cached);});
    if(ready){Answer a;for(auto& t:tasks)a.emplace_back(t.cached,QString());receive(std::move(a),{});return;}
    BladeTrend::background<Answer>(this,[tasks,k,cancel]{
      Answer out;
      for(const auto& t:tasks){
        if(cancel->load())return out;
        try{
          auto value=t.cached;
          if(!value) value=std::make_shared<Result>(analyze(k,*t.snapshot->channels,t.snapshot->params,t.mask,
               [](double ts){return QDateTime::fromSecsSinceEpoch(qint64(std::floor(ts))).date().month();},cancel.get()));
          out.emplace_back(value,QString());
        }catch(const std::exception& ex){out.emplace_back(nullptr,QString::fromUtf8(ex.what()));}
      }
      return out;
    },receive);
  }
  double displayFactor(const Params& params) const {
    return torqueDisplayFactor(displayKind,torqueOutput?torqueOutput->currentIndex():NewtonMetre,params);
  }
  QStringList displayAxes() const {
    auto labels=axes(displayKind);
    if(displayKind==M33||displayKind==M34)labels[1]=QStringLiteral("转矩 (%1)").arg(torqueOutput->currentText());
    return labels;
  }
  void layer(QString name,const Points& values,int group,QColor color,
             QwtPlotCurve::CurveStyle style=QwtPlotCurve::Lines,bool fill=false,double scale=missing())
  {
    if(values.empty())return;
    if(!std::isfinite(scale))scale=current?displayFactor(current->params):1.;
    auto id=name.toStdString();auto& data=shown.addScatterXY(id)->second;
    for(auto p:values)if(std::isfinite(p.x)&&std::isfinite(p.y))data.pushBack({p.x,p.y*scale});
    if(!data.size())return;
    auto* info=plot->addCurve(id,color);if(!info)return;
    auto* curve=info->curve;
    curve->setStyle(style);curve->setSymbol(nullptr);
    curve->setPen(QPen(color,style==QwtPlotCurve::Dots?(group==1?5:2):1.6));
    if(fill)curve->setBrush(color);
    curve->setVisible(visibleLayers[group]);layers.push_back({curve,group});
  }
  static Points histogram(const Result& r,double width)
  {
    Points points;
    for(auto& entry:r.bins){double x=entry.first*width,y=entry.second.n*100./r.raw.size();
      points.insert(points.end(),{{x,0},{x,y},{x+width,y},{x+width,0}});}
    return points;
  }
  double roseValue(const Result& r,int sector) const
  {
    auto it=r.bins.find(sector);
    if(it==r.bins.end())return 0;
    if(roseMetric->currentIndex()==1)return it->second.y;
    if(roseMetric->currentIndex()==2)return std::isfinite(r.sectorPower.at(sector))?r.sectorPower.at(sector):0;
    return 100.*it->second.n/r.raw.size();
  }
  Points roseOutline(const Result& r) const
  {
    Points p;
    const int n=int(r.sectors.size());
    for(int i=0;i<=n;++i){double a=2*pi*i/n,d=roseValue(r,i%n);p.push_back({d*std::sin(a),d*std::cos(a)});}
    return p;
  }
  void drawRose()
  {
    const QColor colors[]={QColor("#4196cf"),QColor("#29b399"),QColor("#e6a43a"),QColor("#d65e54")};
    const int n=int(active->sectors.size());
    const QStringList levels={"<4","4–8","8–12","≥12"};
    for(int s=0;s<n;++s){
      const bool bands=roseMetric->currentIndex()==0;
      for(int b=0;b<(bands?4:1);++b){
        double inner=b?active->sectors[s][b-1].y:0,outer=bands?active->sectors[s][b].y:roseValue(*active,s);
        if(!(outer>inner))continue;
        Points p;
        for(int i=0;i<=8;++i){double a=(s-.5+i/8.)*2*pi/n;p.push_back({outer*std::sin(a),outer*std::cos(a)});}
        for(int i=8;i>=0;--i){double a=(s-.5+i/8.)*2*pi/n;p.push_back({inner*std::sin(a),inner*std::cos(a)});}
        p.push_back(p.front());layer(QString("%1° %2").arg(s*360./n).arg(bands?levels[b]:QString()),p,1,colors[b],QwtPlotCurve::Lines,true);
        if(!layers.empty())layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);
      }
    }
  }
  void render()
  {
    if(displayKind==M56){renderYaw();return;}
    select->setEnabled(true);
    if(!active)return;
    clearPlot();
    const auto& r=*active;const auto& p=current->params;
    emptyHint->setVisible(r.raw.empty());if(r.raw.empty())emptyHint->setText(QStringLiteral("筛选后无有效样本，请检查参数与时间范围"));
    const int k=displayKind;
    if((k==M33||k==M34)&&!std::isfinite(displayFactor(p))){QSignalBlocker block(torqueOutput);torqueOutput->setCurrentIndex(k==M33?NewtonMetre:Percent);}
    const auto labels=displayAxes();
    plot->qwtPlot()->setAxisTitle(QwtPlot::xBottom,labels[0]);plot->qwtPlot()->setAxisTitle(QwtPlot::yLeft,labels[1]);
    layer(k==M01&&p.reference.empty()?QStringLiteral("机组参数估算参考"):current->analysisConfig.value("referenceSelection").toObject().isEmpty()?QStringLiteral("标准曲线参考"):QStringLiteral("标准参考 ")+current->analysisConfig.value("referenceSelection").toObject().value("model").toString(),r.reference,0,QColor("#a57bd5"));
    size_t markedCount = 0;
    Points means;
    for(auto& e:r.bins)means.push_back({e.second.x,e.second.y});
    if(k==M11)drawRose();
    else if(k==M02)layer(QStringLiteral("实测频率"),histogram(r,p.width),1,QColor("#599bc2"),QwtPlotCurve::Lines,true);
    else{
      if(k!=M12)layer(QStringLiteral("分箱均值"),means,1,QColor("#e69a22"),QwtPlotCurve::Dots);
      Points raw,marked;
      std::array<Points,4> colors;
      auto tile=[](const Record& a){return std::make_pair(static_cast<long long>(a.x/5),static_cast<long long>(std::clamp(a.y,-1e12,1e12)));};
      if(!current->marked.empty()){
        for(const auto& point : r.raw)
          if(current->marked.count(point.id)) {
            ++markedCount;
            if(marked.size() < 50000) marked.push_back({point.x, point.y});
          }
      }
      for(auto index:r.display){
        const auto& a=r.raw[index];
        if(k==M12&&density->isChecked()){
          auto v=r.density.at(tile(a));colors[v<5?0:v<20?1:v<100?2:3].push_back({a.x,a.y});
        }else raw.push_back({a.x,a.y});
      }
      const bool lines = sampleStyle->currentIndex() == 1;
      layer(lines ? QStringLiteral("实测折线") : QStringLiteral("实测散点"),
            raw,2,QColor("#538cbc"),lines ? QwtPlotCurve::Lines : QwtPlotCurve::Dots);
      const QColor palette[]={QColor("#6686b8"),QColor("#3ba99b"),QColor("#dc9b3c"),QColor("#d6534a")};
      for(int i=0;i<4;++i)layer(QStringLiteral("密度 %1").arg(i+1),colors[i],2,palette[i],QwtPlotCurve::Dots);
      layer(QStringLiteral("已标注"),marked,2,QColor("#d91d86"),QwtPlotCurve::Dots);
    }
    if(r.fitSegments.empty()) layer(QStringLiteral("拟合结果"),r.fit,3,QColor("#e86137"));
    else for(size_t i=0;i<r.fitSegments.size();++i){
      layer(QStringLiteral("拟合结果 %1").arg(qulonglong(i+1)),r.fitSegments[i],3,QColor("#e86137"),
            r.fitSegments[i].size()==1?QwtPlotCurve::Dots:QwtPlotCurve::Lines);
      if(!layers.empty()){layers.back().first->setTitle(QStringLiteral("实测拟合"));
        if(i)layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);}
    }
    if(k==M03&&std::isfinite(r.peakX))layer(QStringLiteral("最大 Cp %1 · λ %2").arg(num(r.peakY),num(r.peakX)),
      {{r.peakX,r.peakY}},3,QColor("#df2a8c"),QwtPlotCurve::Dots);
    for(size_t i=0;i<comparisons.size();++i){
      const auto& pair=comparisons[i]; const auto& compared=*pair.second;
      if(!compared.fitSegments.empty()){
        for(size_t part=0;part<compared.fitSegments.size();++part){
          const auto& segment=compared.fitSegments[part];
          layer(QStringLiteral("对比 ")+pair.first+QString(" #%1").arg(qulonglong(part+1)),segment,3,QColor::fromHsv(int((125+67*i)%360),180,205),
                segment.size()==1?QwtPlotCurve::Dots:QwtPlotCurve::Lines,false,comparisonScale(pair.first));
          if(!layers.empty()){layers.back().first->setTitle(QStringLiteral("对比 ")+pair.first);
            if(part)layers.back().first->setItemAttribute(QwtPlotItem::Legend,false);}
        }
        continue;
      }
      Points path;
      if(k==M11)path=roseOutline(compared);
      else if(k==M12){
        for(auto index:compared.display){const auto& a=compared.raw[index];path.push_back({a.x,a.y});}
      }else path=compared.fit;
      layer(QStringLiteral("对比 ")+pair.first,path,3,QColor::fromHsv(int((125+67*i)%360),180,205),
            k==M12?QwtPlotCurve::Dots:QwtPlotCurve::Lines,false,comparisonScale(pair.first));
    }
    plot->setKeepRatioXY(k==M11);plot->zoomOut(false);
    if(k==M01&&!r.raw.empty()){auto rect=plot->currentBoundingRect();rect.setLeft(0);rect.setRight(20);plot->setZoomRectangle(rect,false);}
    plot->replot();
    QString summary=QStringLiteral("有效 %1　已筛除 %2　标注 %3").arg(qulonglong(r.raw.size())).arg(qulonglong(r.rejected)).arg(qulonglong(markedCount));
    if(k==M32)summary+=QStringLiteral("　%4　拟合样本 %1　最低转速 %2 rpm / 最低功率 %3 kW（仅筛拟合）")
      .arg(qulonglong(r.fitSamples)).arg(num(p.powerFitMinRpm),num(p.powerFitMinPower)).arg(p.powerSmooth?QStringLiteral("平滑趋势拟合"):QStringLiteral("分箱插值"));
    if(k==M33)summary+=QStringLiteral("　来源：有功功率 ÷ 效率 ÷ 角速度；内部计算 N·m，转矩测点单位不适用");
    if(r.raw.empty())summary=QStringLiteral("筛选后无有效样本，请检查时间范围、测点关联和筛选条件。");
    if(k==M02)summary+=std::isfinite(r.shape)?QStringLiteral("　Weibull k=%1，A=%2 m/s").arg(num(r.shape),num(r.scale)):QStringLiteral("　样本不足以估计 Weibull 参数");
    if(k==M41)summary+=QStringLiteral("　实测传动比 %1").arg(num(r.slope));
    if(k==M33||k==M34){
      summary+=QStringLiteral("　拟合候选样本 %1　拟合最低转速 %2 rpm　分箱 %3 rpm")
        .arg(qulonglong(r.fitSamples)).arg(num(p.torqueFitMin),num(binWidth(k,p)));
      if(r.fit.empty())summary+=QStringLiteral("　不同转速箱不足，未生成拟合线");
      if(p.torqueNonnegative)summary+=QStringLiteral("　拟合输出下限 0");
      if(k==M34)summary+=QStringLiteral("　输入 %1 → 内部 %　额定转矩 %2 N·m")
        .arg(QStringList{"%","N·m","kN·m"}.value(p.torqueUnit),num(torqueReference(p)));
    }
    if(k==M33||k==M34)summary+=QStringLiteral("　显示/导出 %1").arg(torqueOutput->currentText());
    if(k==M11)summary+=QStringLiteral("　正北向上，顺时针　风速分级 <4 / 4–8 / 8–12 / ≥12 m/s");
    if(k==M01){summary+=energySummary();
      bool decline=false;for(size_t i=1;i<p.reference.size();++i)if(p.reference[i].x>=p.ratedWind&&p.reference[i].y<p.reference[i-1].y)decline=true;
      if(decline)summary+=QStringLiteral("　注意：导入标准曲线含高风速下降段，已按原值显示");}
    if(!workspaceContext.isEmpty())summary+=QStringLiteral("　已应用左栏时间/条件筛选");
    makeTables();status->setText(summary);setProperty("bladeFitResultsReady",true);
  }
  static double powerAt(const Result& r,const Params& p,double x)
  {
    if(x<p.cutIn||x>p.cutOut)return 0;
    return interpolate(r.fit,x);
  }
  QString energySummary() const
  {
    double total=0,covered=0,energy=0;
    for(const auto& b:active->resource){
      const double x=(b.first+.5)*current->params.width;
      total+=b.second;const double y=powerAt(*active,current->params,x);
      if(std::isfinite(y)){covered+=b.second;energy+=b.second*y;}
    }
    return total>0&&covered>0?QStringLiteral("　覆盖风况年化电量 %1 MWh（时间覆盖 %2%）")
      .arg(num(8.76*energy/total),num(100*covered/total)):QString();
  }
  double comparisonScale(QString name) const {
    const auto found=std::find_if(pool.begin(),pool.end(),[&](const auto& entry){return entry->name==name;});
    return displayFactor(found==pool.end()?current->params:(*found)->params);
  }
  Points compareValues(const Result& r) const
  {
    if(displayKind==M11){
      Points values;
      for(int i=0;i<int(r.sectors.size());++i)values.push_back({360.*i/r.sectors.size(),roseValue(r,i)});
      return values;
    }
    if(displayKind==M12|| (displayKind==M02&&r.fit.empty())){
      Points values;
      for(auto& b:r.bins) values.push_back({b.second.x,displayKind==M02?100.*b.second.n/r.raw.size():b.second.y});
      return values;
    }
    return r.fit;
  }
  void makeTables()
  {
    const auto& r=*active;const int k=displayKind;const double scale=displayFactor(current->params);
    stats={{"箱序号",displayAxes()[0]+"均值",displayAxes()[1]+"均值","样本数","样本标准差","最小值","最大值","拟合值","参考值","偏差(%)","频率(%)","扇区平均功率(kW)"}};
    if(k==M02){
      stats={{"箱序号","风速下界 (m/s)","风速上界 (m/s)","样本数","实测频率 (%)","Weibull 频率 (%)"}};
      const double width = current->params.width;
      for(const auto& entry : r.bins){
        const double lower = entry.first * width;
        const double upper = lower + width;
        const double expected = std::isfinite(r.shape)
          ? 100 * (std::exp(-std::pow(lower/r.scale, r.shape)) - std::exp(-std::pow(upper/r.scale, r.shape)))
          : missing();
        stats.append({QString::number(qlonglong(entry.first)), num(lower), num(upper),
                      QString::number(qulonglong(entry.second.n)), num(100.*entry.second.n/r.raw.size()),
                      num(expected)});
      }
    }
    else for(auto& entry:r.bins){
      const auto& b=entry.second;double ref=interpolate(r.reference,b.x),fit=fittedValue(r,b.x);
      stats.append({QString::number(qlonglong(entry.first)),num(b.x),num(b.y*scale),QString::number(qulonglong(b.n)),num(b.sd()*scale),num(b.lo*scale),num(b.hi*scale),
                   num(fit*scale),num(ref*scale),num(ref!=0?100*(fit-ref)/ref:missing()),num(100.*b.n/r.raw.size()),
                   k==M11?num(r.sectorPower.at(size_t(entry.first))):QString()});
    }
    report={{"当前曲线集","比较曲线集","曲线类型","共同取样点","平均差值","平均相对偏差(%)","基线峰值横坐标","对比峰值横坐标","峰值差","共同风况覆盖率(%)","覆盖区间年化电量差(kWh)"}};
    for(auto& item:comparisons){
      const auto& other=*item.second;Bin deltas,relative;
      const auto baseValues=compareValues(r),otherValues=compareValues(other);
      for(auto b:baseValues){double y=other.fitSegments.empty()?interpolate(otherValues,b.x):fittedValue(other,b.x);if(!std::isfinite(y))continue;
        y*=comparisonScale(item.first);const double baseline=b.y*scale;
        deltas.add(b.x,y-baseline);if(std::abs(baseline)>1e-9)relative.add(b.x,100*(y-baseline)/std::abs(baseline));}
      double energy=0,covered=0,total=0;
      if(k==M01)for(auto& b:r.resource){
        double x=(b.first+.5)*current->params.width;total+=b.second;
        double a=powerAt(r,current->params,x);
        auto saved=std::find_if(pool.begin(),pool.end(),[&](const auto& s){return s->name==item.first;});
        double c=saved!=pool.end()?powerAt(other,(*saved)->params,x):missing();
        if(std::isfinite(a)&&std::isfinite(c)){covered+=b.second;energy+=(c-a)*b.second;}
      }
      auto peak=[](const Points& pts){return pts.empty()?Point{missing(),missing()}:
        *std::max_element(pts.begin(),pts.end(),[](Point a,Point b){return a.y<b.y;});};
      auto a=peak(baseValues),b=peak(otherValues);
      report.append({current->name,item.first,kinds()[k],QString::number(qulonglong(deltas.n)),num(deltas.n?deltas.y:missing()),
        num(relative.n?relative.y:missing()),num(a.x),num(b.x),num(b.y*comparisonScale(item.first)-a.y*scale),total?num(100.*covered/total):QString(),
        covered?num(8760*energy/total):QString()});
    }
  }
  void showTable(const QVector<QStringList>& rows,QString name)
  {
    if(rows.isEmpty())return;
    QDialog d(this);d.setWindowTitle(name);d.resize(950,450);QVBoxLayout l(&d);
    auto* t=new QTableWidget(rows.size()-1,rows.front().size());t->setHorizontalHeaderLabels(rows.front());
    for(int i=1;i<rows.size();++i)for(int j=0;j<rows[i].size();++j)t->setItem(i-1,j,new QTableWidgetItem(rows[i][j]));
    t->setObjectName("bladeFitResultTable");t->setEditTriggers(QAbstractItemView::NoEditTriggers);t->resizeColumnsToContents();l.addWidget(t);
    auto* save=new QPushButton(QStringLiteral("导出 CSV"));save->setObjectName("bladeFitExportCsv");l.addWidget(save);
    connect(save,&QPushButton::clicked,&d,[&]{saveCsv(&d,name,rows);});d.exec();
  }
  void selection(QPoint end)
  {
    if(!active||!current||displayKind==M11||displayKind==M02)return;
    auto xy=[this](QPoint pos){return QPointF(plot->qwtPlot()->invTransform(QwtPlot::xBottom,pos.x()),
                                              plot->qwtPlot()->invTransform(QwtPlot::yLeft,pos.y())/displayFactor(current->params));};
    const auto a=xy(begin),b=xy(end);
    const int mode=select->currentIndex();
    if(begin==end||(mode>=3 && a.x()==b.x()))return;
    const QRectF rect=QRectF(a,b).normalized();
    auto raw=active;
    BladeTrend::background<Masks>(this,[a,b,rect,mode,raw]{
      Masks chosen;
      for(const auto& pt:raw->raw){
        if(pt.x<rect.left()||pt.x>rect.right())continue;
        bool hit=rect.contains(QPointF(pt.x,pt.y));
        if(mode>=3){double line=a.y()+(b.y()-a.y())*(pt.x-a.x())/(b.x()-a.x());hit=mode==3?pt.y>line:pt.y<line;}
        if(hit)chosen.insert(pt.id);
      }
      return chosen;
    },[this,mode,raw](Masks chosen,QString error){
      if(!error.isEmpty()){status->setText(error);return;}
      if(raw!=active||!current||chosen.empty())return;
      if(undoStack.size()==16)undoStack.erase(undoStack.begin());
      undoStack.emplace_back(current->excluded,current->marked);
      if(mode==2){current->marked.insert(chosen.begin(),chosen.end());render();}
      else{current->excluded.insert(chosen.begin(),chosen.end());current->cache.clear();current->yawResult.reset();calculate();}
    });
  }
protected:
  bool eventFilter(QObject* watched,QEvent* event) override
  {
    if(watched==canvas&&event->type()==QEvent::Resize&&emptyHint)emptyHint->setGeometry(canvas->rect());
    if(watched==canvas&&displayKind==M56&&yawActive&&event->type()==QEvent::ToolTip){
      if(yawView->currentIndex()==2){
        auto* e=static_cast<QHelpEvent*>(event);
        const double x=plot->qwtPlot()->invTransform(QwtPlot::xBottom,e->pos().x());
        const auto& cfg=yawActive->config;
        const int id=BladeYawPeak::idx(x,cfg.angleLow,cfg.angleHigh,cfg.angleStep);
        QString hint="选择单个风速段查看实测和匹配均值";
        for(const auto& b:(yawSector->currentIndex()==0?yawActive->peak:yawSector->currentIndex()==9?yawActive->customPeak:yawActive->sectorPeaks[yawSector->currentIndex()-1]).bands)if(b.index==yawWind->currentData().toInt()){
          hint="此角度箱缺少样本";
          for(const auto& a:b.bins)if(a.index==id){
            hint=QString("风速 %1 m/s，角度 %2°，时间桶 %3\n实测 %4 kW，同风速匹配 %5 kW，零附近基线 %6 kW\n本风速段覆盖 %7 s，连续片段 %8")
              .arg(BladeYawUI::range(b.low,b.high),num(a.angle)).arg(qulonglong(a.blocks))
              .arg(num(a.power),std::isfinite(a.matched)?num(a.matched):"不足",std::isfinite(b.baseline)?num(b.baseline):"不足",num(b.coveredSeconds)).arg(qulonglong(b.segments));break;
          }
        }
        QToolTip::showText(e->globalPos(),hint,canvas);return true;
      }
      const auto* e=static_cast<QHelpEvent*>(event);const double x=plot->qwtPlot()->invTransform(QwtPlot::xBottom,e->pos().x());
      const auto& c=yawActive->config;const bool pair=yawView->currentIndex()==1;const int band=yawWind->currentData().toInt();
      if(pair){const int bin=BladeYaw::index(x,c.positiveLow,c.positiveHigh,c.pairStep);
        if(bin>=0){const auto a=BladeYaw::aggregate(*yawActive,band,bin);const auto ranges=BladeYawUI::pairRange(c,bin);
          QToolTip::showText(e->globalPos(),QString("正侧 %1° ↔ 负侧 %2°\n共同权重 %3；有效单元 %4；覆盖 %5%\n功率差 %6 kW；风速差 %7 m/s\n%8")
            .arg(ranges[0],ranges[1]).arg(qulonglong(a.weight)).arg(qulonglong(a.eligible)).arg(num(100*a.coverage))
            .arg(a.weight?num(a.delta):"—",a.weight?num(a.windDelta):"—",QString::fromStdString(a.outcome)),canvas);}
      }else{
        const int bin=BladeYaw::index(x,c.angleLow,c.angleHigh,c.angleStep);QStringList lines;
        for(const auto& b:yawActive->bins)if(b.angleBin==bin&&(band<0||b.windBin==band)){
          const auto& s=yawUnit->currentIndex()?b.stats.percent:b.stats.residual;
          lines<<QString("%1 m/s，样本 %2，均值 %3，SD %4").arg(BladeYawUI::windRange(c,b.windBin))
            .arg(qulonglong(s.n)).arg(s.n?num(s.y):"—",s.n?num(s.sd()):"—");if(lines.size()>=8)break;
        }
        if(!lines.empty())QToolTip::showText(e->globalPos(),lines.join('\n'),canvas);
      }
      return true;
    }
    if(watched==canvas&&event->type()==QEvent::Resize&&emptyHint)emptyHint->setGeometry(canvas->rect());
    if(watched==canvas&&displayKind==M56&&yawActive&&event->type()==QEvent::MouseButtonRelease){
      if(yawView->currentIndex()==2){yawTables->show();yawTables->setCurrentIndex(3);return false;}
      const auto* e=static_cast<QMouseEvent*>(event);
      const double x=plot->qwtPlot()->invTransform(QwtPlot::xBottom,e->pos().x());
      const auto& c=yawActive->config;const bool pair=yawView->currentIndex()==1;
      selectedYawBin=BladeYaw::index(x,pair?c.positiveLow:c.angleLow,pair?c.positiveHigh:c.angleHigh,pair?c.pairStep:c.angleStep);
      renderYaw();yawTables->show();const int tab=pair?0:1;yawTables->setCurrentIndex(tab);
      auto* table=yawTable[tab];const auto& rows=pair?yawPairRows:yawBinRows;
      for(int i=1;i<rows.size();++i){const double lo=rows[i][2].section(QStringLiteral("～"),0,0).toDouble();
        const int bin=BladeYaw::index(lo,pair?c.positiveLow:c.angleLow,pair?c.positiveHigh:c.angleHigh,pair?c.pairStep:c.angleStep);
        if(bin==selectedYawBin){QSignalBlocker block(table);table->selectRow(i-1);table->scrollToItem(table->item(i-1,0));break;}}
    }
    if (watched==canvas && event->type()==QEvent::ToolTip)
    {
      auto* help=static_cast<QHelpEvent*>(event);
      const Record* nearest=nullptr;
      double best=64.0;
      if (active && !select->currentIndex() && visibleLayers[2] && displayKind!=M02 && displayKind!=M11)
      {
        auto* chart=plot->qwtPlot();
        for (const auto index : active->display)
        {
          const auto& point=active->raw[index];
          const double dx=chart->transform(QwtPlot::xBottom,point.x)-help->pos().x();
          const double dy=chart->transform(QwtPlot::yLeft,point.y*displayFactor(current->params))-help->pos().y();
          const double distance=dx*dx+dy*dy;
          if (distance<best) {best=distance;nearest=&point;}
        }
      }
      if (!nearest) QToolTip::hideText();
      else
      {
        const bool calendar=BladeTimeDisplay::isCalendarTime(nearest->t);
        const auto time=BladeTimeDisplay::format(nearest->t,calendar,calendar,calendar,
            BladeTimeDisplay::precision()==BladeTimeDisplay::Seconds ? 0 : 3);
        const auto names=displayAxes();
        QToolTip::showText(help->globalPos(),QStringLiteral("%1：%2\n%3：%4\n时间：%5")
            .arg(names.value(0), num(nearest->x), names.value(1), num(nearest->y*displayFactor(current->params)), time),canvas);
      }
      return true;
    }
    if(watched==canvas&&select->currentIndex()&&active &&displayKind!=M02&&displayKind!=M11){
      if(event->type()==QEvent::MouseButtonPress){
        auto* e=static_cast<QMouseEvent*>(event);if(e->button()!=Qt::LeftButton)return false;
        begin=e->pos();selecting=true;rubber->updateDrag(begin,begin,select->currentIndex()>=3);return true;
      }
      if(selecting&&event->type()==QEvent::MouseMove){auto* e=static_cast<QMouseEvent*>(event);
        rubber->updateDrag(begin,e->pos(),select->currentIndex()>=3);return true;}
      if(selecting&&event->type()==QEvent::MouseButtonRelease){selecting=false;rubber->hide();
        selection(static_cast<QMouseEvent*>(event)->pos());return true;}
    }
    return QWidget::eventFilter(watched,event);
  }
public:
  explicit Panel(PJ::PlotDataMapRef& src,std::function<void()> closePage,QWidget* parent=nullptr)
    :QWidget(parent),source(src)
  {
    config=QJsonDocument::fromJson(QSettings().value("BladeScope/curveAnalysis").toByteArray()).object();
    auto* layout=new QVBoxLayout(this);layout->setContentsMargins(3,2,3,3);
    auto* topWidget=new QWidget;BladeUI::toolbar(topWidget);
    auto* top=new QHBoxLayout(topWidget);top->setContentsMargins(0,0,0,0);top->setSpacing(6);
    auto* toolbarScroll=new QScrollArea;toolbarScroll->setWidgetResizable(true);toolbarScroll->setFrameShape(QFrame::NoFrame);
    toolbarScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);toolbarScroll->setMaximumHeight(60);
    toolbarScroll->setWidget(topWidget);layout->addWidget(toolbarScroll);
    auto button=[this](QHBoxLayout* line,QString title,auto fn){
      auto* b=new QPushButton(title);line->addWidget(b);connect(b,&QPushButton::clicked,this,fn);return b;};
    button(top,"时序图",closePage)->setObjectName("bladeFitBack");auto* activeMode=new QPushButton(QStringLiteral("曲线分析"));activeMode->setCheckable(true);activeMode->setChecked(true);top->addWidget(activeMode);
    kind=new QComboBox;kind->setObjectName("bladeFitKind");kind->addItems(kinds());top->addWidget(kind);
    button(top,"测点与机组参数",[this]{settings();});button(top,"获取数据",[this]{reload();})->setObjectName("bladeFitReload");
    torqueOutput=new QComboBox;torqueOutput->setObjectName("bladeTorqueOutput");torqueOutput->addItems({"%","N·m","kN·m"});
    torqueOutput->setToolTip("显示/导出转矩单位；切换不会重新获取数据或拟合");torqueOutput->hide();top->addWidget(torqueOutput);
    connect(torqueOutput,qOverload<int>(&QComboBox::activated),this,[this](int index){
      if(!current||!active||(displayKind!=M33&&displayKind!=M34))return;
      if(!std::isfinite(torqueDisplayFactor(displayKind,index,current->params))){
        QMessageBox::warning(this,"转矩单位","缺少额定转矩，请在机组参数中填写额定转矩或功率、效率和额定转速。");
        QSignalBlocker block(torqueOutput);torqueOutput->setCurrentIndex(displayKind==M33?NewtonMetre:Percent);return;}
      config[displayKind==M33?"m33OutputUnit":"m34OutputUnit"]=index;persist();render();
    });
    yawControls=new QWidget;auto* yawLine=new QHBoxLayout(yawControls);yawLine->setContentsMargins(0,0,0,0);
    yawView=new QComboBox;yawView->setObjectName("m56View");yawView->addItems({"功率残差","正负角度配对","分风速偏航曲线"});yawView->setMaximumWidth(210);yawView->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);yawView->setMinimumContentsLength(10);yawLine->addWidget(yawView);
    yawSector=new QComboBox;yawSector->setObjectName("m56Sector");
    yawSector->addItems({"全部方向","北 337.5°～22.5°","东北 22.5°～67.5°","东 67.5°～112.5°","东南 112.5°～157.5°","南 157.5°～202.5°","西南 202.5°～247.5°","西 247.5°～292.5°","西北 292.5°～337.5°","自定义风向范围"});
    yawSector->setMaximumWidth(180);yawLine->addWidget(yawSector);
    yawWind=new QComboBox;yawWind->setObjectName("m56WindBand");yawWind->addItem("全部风速段",-1);yawWind->setMaximumWidth(150);yawLine->addWidget(yawWind);
    yawUnit=new QComboBox;yawUnit->setObjectName("m56Unit");yawUnit->addItems({"kW","%"});yawLine->addWidget(yawUnit);
    yawSpread=new QCheckBox("±1 SD");yawSpread->setToolTip("样本离散度，最多绘制1000箱；全量统计见结果表");yawLine->addWidget(yawSpread);
    auto* yawExport=new QToolButton;yawExport->setText("导出");yawExport->setPopupMode(QToolButton::InstantPopup);
    auto* yawExportMenu=new QMenu(yawExport);yawExport->setMenu(yawExportMenu);yawLine->addWidget(yawExport);
    auto exportYaw=[this](bool pairs){if(!yawActive)return;auto rows=yawMetadata();rows.append(QStringList{});
      rows+=pairs?yawPairRows:yawBinRows;saveCsv(this,pairs?"M56 配对结果 CSV":"M56 残差明细 CSV",rows);};
    connect(yawExportMenu->addAction("配对结果 CSV"),&QAction::triggered,this,[exportYaw]{exportYaw(true);});
    connect(yawExportMenu->addAction("残差分箱 CSV"),&QAction::triggered,this,[exportYaw]{exportYaw(false);});
    connect(yawExportMenu->addAction("峰值分析 CSV"),&QAction::triggered,this,[this]{if(!yawActive)return;
      const int old=yawView->currentIndex();{QSignalBlocker block(yawView);yawView->setCurrentIndex(2);}renderYaw();
      auto rows=yawQualityRows;rows.append(QStringList{});rows+=yawPeakRows;rows.append(QStringList{});rows+=yawPeakBinRows;
      saveCsv(this,"M56 分风速峰值分析 CSV",rows);{QSignalBlocker block(yawView);yawView->setCurrentIndex(old);}renderYaw();});
    top->addWidget(yawControls);yawControls->hide();
    auto updateYaw=[this]{if(displayKind==M56&&yawActive){selectedYawBin=-1;renderYaw();}};
    connect(yawView,qOverload<int>(&QComboBox::currentIndexChanged),this,[this,updateYaw](int view){
      {QSignalBlocker block(yawUnit);yawUnit->setItemText(1,view==2?"相对零度变化 (%)":"%");yawUnit->setCurrentIndex(0);}
      if(view==2){yawTables->hide();QSignalBlocker block(yawTables);yawTables->setCurrentIndex(3);}
      updateYaw();
    });
    connect(yawSector,qOverload<int>(&QComboBox::currentIndexChanged),this,updateYaw);
    connect(yawWind,qOverload<int>(&QComboBox::currentIndexChanged),this,updateYaw);
    connect(yawUnit,qOverload<int>(&QComboBox::currentIndexChanged),this,updateYaw);
    connect(yawSpread,&QCheckBox::toggled,this,updateYaw);
    top->addStretch();
    poolMenu=new QToolButton;poolMenu->setText("曲线集比较");poolMenu->setPopupMode(QToolButton::InstantPopup);compareMenu=new QMenu(poolMenu);poolMenu->setMenu(compareMenu);top->addWidget(poolMenu);
    auto* saveSet=compareMenu->addAction("保存当前曲线集");
    connect(saveSet,&QAction::triggered,this,[this]{
      if(!current||!active)return;
      bool ok=false;auto name=QInputDialog::getText(this,"曲线集","名称",QLineEdit::Normal,{},&ok).trimmed();if(!ok||name.isEmpty())return;
      for(auto s:pool)if(s->name==name){QMessageBox::information(this,"曲线集","已有同名曲线集");return;}
      auto copy=std::make_shared<Snapshot>(*current);copy->name=name;pool.push_back(copy);
      auto* action=compareMenu->addAction(name);action->setCheckable(true);action->setData(int(pool.size()-1));
      connect(action,&QAction::toggled,this,[this]{calculate();});
    });
    auto* reset=compareMenu->addAction("清空比较池");
    connect(reset,&QAction::triggered,this,[this]{for(auto* a:compareMenu->actions())if(a->isCheckable())delete a;pool.clear();calculate();});
    compareMenu->addSeparator();
    plotSplit=new QSplitter(Qt::Vertical);layout->addWidget(plotSplit,1);
    plot=new AnalysisPlot(shown,this);plot->qwtPlot()->setObjectName("bladeFitPlot");plotSplit->addWidget(plot);plot->activateGrid(true);plot->activateLegend(true);
    yawDifference=new AnalysisPlot(yawDifferenceData,this);plotSplit->addWidget(yawDifference);yawDifference->hide();
    QMetaObject::invokeMethod(yawDifference,"setModeXY",Qt::DirectConnection,Q_ARG(bool,true));
    yawDifference->activateGrid(true);yawDifference->setContextMenuEnabled(false);plotSplit->setStretchFactor(0,3);plotSplit->setStretchFactor(1,1);
    auto linkYaw=[this](AnalysisPlot* target,QRectF changed){
      if(displayKind!=M56||yawView->currentIndex()!=1)return;
      auto rect=target->currentBoundingRect();rect.setLeft(changed.left());rect.setRight(changed.right());
      target->setZoomRectangle(rect,false);target->replot();
    };
    connect(plot,&PlotWidget::rectChanged,this,[this,linkYaw](PlotWidget*,QRectF rect){linkYaw(yawDifference,rect);});
    connect(yawDifference,&PlotWidget::rectChanged,this,[this,linkYaw](PlotWidget*,QRectF rect){linkYaw(plot,rect);});
    plot->setContextMenuEnabled(false);plot->qwtPlot()->setAcceptDrops(false);
    canvas=plot->qwtPlot()->canvas();rubber=new SelectionGuide(canvas);
    emptyHint=new QLabel(QStringLiteral("请关联测点并点击「获取数据」"),canvas);emptyHint->setAlignment(Qt::AlignCenter);
    emptyHint->setAttribute(Qt::WA_TransparentForMouseEvents);emptyHint->setGeometry(canvas->rect());
    auto* toolsWidget=new QWidget;auto* tools=new QHBoxLayout(toolsWidget);tools->setContentsMargins(0,0,0,0);
    auto* toolsScroll=new QScrollArea;fitTools=toolsScroll;toolsScroll->setWidgetResizable(true);toolsScroll->setFrameShape(QFrame::NoFrame);
    toolsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);toolsScroll->setMaximumHeight(60);
    toolsScroll->setWidget(toolsWidget);layout->addWidget(toolsScroll);
    auto* legendToggle=new QCheckBox("图例");legendToggle->setChecked(true);tools->addWidget(legendToggle);
    connect(legendToggle,&QCheckBox::toggled,this,[this](bool on){plot->activateLegend(on);plot->replot();});
    select=new QComboBox;
    select->addItems({"浏览","框选排除","框选标注","上界线以上排除","下界线以下排除"});tools->addWidget(select);
    button(tools,"撤销",[this]{if(!current||undoStack.empty())return;
      auto old=std::move(undoStack.back());undoStack.pop_back();current->excluded=std::move(old.first);current->marked=std::move(old.second);current->cache.clear();current->yawResult.reset();calculate();});
    for(int i=0;i<4;++i){auto* c=new QCheckBox(QStringList{"参考","分箱","散点","拟合 / 对比"}[i]);c->setChecked(true);tools->addWidget(c);
      connect(c,&QCheckBox::toggled,this,[this,i](bool on){visibleLayers[i]=on;for(auto item:layers)if(item.second==i)item.first->setVisible(on);plot->replot();});}
    sampleStyle=new QComboBox;
    sampleStyle->addItems({QStringLiteral("实测散点"),QStringLiteral("实测折线")});
    tools->addWidget(sampleStyle);
    connect(sampleStyle,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{if(active) render();});
    density=new QCheckBox("密度着色");tools->addWidget(density);
    const auto updateSampleStyle=[this]{
      const auto k=kind->currentIndex();
      sampleStyle->setEnabled(k!=M02 && k!=M11 && !(k==M12 && density->isChecked()));
    };
    connect(kind,qOverload<int>(&QComboBox::currentIndexChanged),this,updateSampleStyle);
    connect(density,&QCheckBox::toggled,this,updateSampleStyle);
    roseMetric=new QComboBox;roseMetric->addItems({"频率 (%)","平均风速 (m/s)","平均功率 (kW)"});tools->addWidget(roseMetric);
    tools->addStretch();
    fitOutput=new QWidget;auto* out=new QHBoxLayout(fitOutput);out->setContentsMargins(0,0,0,0);layout->addWidget(fitOutput);status=new QLabel;status->setObjectName("bladeFitStatus");status->setWordWrap(true);out->addWidget(status,1);
    yawExpand=button(out,"分析结果 ▾",[this]{yawTables->setVisible(!yawTables->isVisible());});yawExpand->hide();
    yawTables=new QTabWidget;yawTables->setMaximumHeight(240);yawTables->hide();layout->addWidget(yawTables);
    for(int i=0;i<5;++i){auto* table=new QTableWidget;table->setObjectName(QString("m56Results%1").arg(i));
      table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->setSelectionBehavior(QAbstractItemView::SelectRows);yawTable[i]=table;
      yawTables->addTab(table,QStringList{"配对结果","残差分箱","数据质量","候选峰值","峰值分箱"}[i]);
      connect(table,&QTableWidget::cellClicked,this,[this,i](int row,int){
        if(i==3&&yawActive&&yawSector->currentIndex()==0&&row+1<yawPeakRows.size()){
          const auto label=yawPeakRows[row+1].last();const int sector=yawSector->findText(label);
          if(sector>0)yawSector->setCurrentIndex(sector);return;
        }
        if(i>=2||!yawActive)return;const auto& rows=i==0?yawPairRows:yawBinRows;if(row+1>=rows.size())return;
        const auto& c=yawActive->config;const double lo=rows[row+1][2].section(QStringLiteral("～"),0,0).toDouble();
        {QSignalBlocker block(yawView);yawView->setCurrentIndex(i==0?1:0);}
        selectedYawBin=BladeYaw::index(lo,i==0?c.positiveLow:c.angleLow,i==0?c.positiveHigh:c.angleHigh,i==0?c.pairStep:c.angleStep);
        renderYaw();QSignalBlocker block(yawTable[i]);yawTable[i]->selectRow(row);
      });
    }
    connect(yawTables,&QTabWidget::currentChanged,this,[this](int i){if(i>=3&&yawActive&&yawView->currentIndex()!=2)yawView->setCurrentIndex(2);});
    button(out,"拟合信息",[this]{
      if(!active)return;
      QVector<QStringList> rows{{"曲线集","公式（z=(x−中心)/尺度）","下限","上限","中心","尺度","系数（升幂）"}};
      auto append=[&](QString set,const Result& r){for(auto& part:r.models){
        QStringList coeff;for(auto value:part.coefficients)coeff<<num(value);
        rows.append({set,QString::fromStdString(part.formula),num(part.low),num(part.high),
                     num(part.origin),num(part.scale),coeff.join(", ")});
      }};
      append(current->name,*active);for(auto& item:comparisons)append(item.first,*item.second);
      if(rows.size()==1){QMessageBox::information(this,"拟合信息","此图使用实测分布或分组统计，详见分箱统计。");return;}
      showTable(rows,"拟合信息");
    })->setObjectName("bladeFitFormula");
    button(out,"导出图片",[this]{
      if(displayKind==M56&&yawActive){auto path=QFileDialog::getSaveFileName(this,"导出 M56 图片",{},"PNG (*.png)");
        if(!path.isEmpty()&&!plotSplit->grab().save(path,"PNG"))QMessageBox::warning(this,"导出图片","无法保存图片");return;}
      if(active)QMetaObject::invokeMethod(plot,"on_savePlotToFile",Qt::DirectConnection);});
    button(out,"导出拟合点",[this]{
      if(displayKind==M56&&yawActive){auto rows=yawMetadata();rows.append(QStringList{});rows+=yawView->currentIndex()==2?yawPeakBinRows:yawView->currentIndex()==1?yawPairRows:yawBinRows;saveCsv(this,"M56 分析结果",rows);return;}
      if(!active)return;
      QVector<QStringList> rows{{"曲线集","分析类型",displayAxes()[0],displayAxes()[1],"分段"}};
      auto append=[&](QString name,const Result& r){
        const double scale=name==current->name?displayFactor(current->params):comparisonScale(name);
        if(r.fitSegments.empty())for(auto pt:compareValues(r))rows.append({name,kinds()[displayKind],num(pt.x),num(pt.y*scale),"1"});
        else for(size_t i=0;i<r.fitSegments.size();++i)for(auto pt:r.fitSegments[i])
          rows.append({name,kinds()[displayKind],num(pt.x),num(pt.y*scale),QString::number(qulonglong(i+1))});
      };
      append(current->name,*active);for(auto& item:comparisons)append(item.first,*item.second);
      saveCsv(this,"导出拟合点",rows);
    });
    button(out,"分箱统计",[this]{if(displayKind==M56){yawTables->show();yawTables->setCurrentIndex(yawView->currentIndex()==2?4:1);return;}showTable(stats,"分箱统计");})->setObjectName("bladeFitBins");button(out,"对比报告",[this]{if(displayKind==M56){yawTables->show();yawTables->setCurrentIndex(yawView->currentIndex()==2?3:0);return;}showTable(report,"曲线对比报告");});
    pitchPanel=new BladePitchUI::Panel(this);layout->addWidget(pitchPanel,1);pitchPanel->hide();
    connect(kind,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int k){density->setVisible(k==M12);roseMetric->setVisible(k==M11);calculate();});
    connect(density,&QCheckBox::toggled,this,[this]{render();});
    connect(roseMetric,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{render();});
    cursor=new QwtPlotPicker(QwtPlot::xBottom,QwtPlot::yLeft,QwtPicker::CrossRubberBand,QwtPicker::AlwaysOn,canvas);
    cursor->setStateMachine(new QwtPickerTrackerMachine);
    cursor->setTrackerPen(QPen(palette().color(QPalette::WindowText)));
    cursor->setRubberBandPen(QPen(palette().color(QPalette::Mid),0,Qt::DotLine));
    connect(select,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int i){cursor->setEnabled(i==0);});
    refreshTimer=new QTimer(this);refreshTimer->setSingleShot(true);refreshTimer->setInterval(150);
    connect(refreshTimer,&QTimer::timeout,this,[this]{if(dirty&&isVisible())reload();});
    density->hide();roseMetric->hide();
    canvas->installEventFilter(this);
  }
  void setWorkspaceContext(const QJsonObject& context){
    if(workspaceContext==context)return;workspaceContext=context;dirty=true;
    ++loadGeneration;++generation;if(stop)stop->store(true);
    if(auto* reloadButton=findChild<QPushButton*>("bladeFitReload"))reloadButton->hide();
    setProperty("bladeFitResultsReady",false);status->setText(QStringLiteral("左栏设置已修改，请点击作图"));
  }
  void plotWorkspace(const QJsonObject& context){setWorkspaceContext(context);reload();}
  void showWorkspaceStatistics(){if(displayKind==M56){yawTables->show();yawTables->setCurrentIndex(2);}else showTable(stats,QStringLiteral("分箱统计"));}
  QJsonObject workspaceConfiguration()const{return config;}
  void restoreWorkspaceConfiguration(const QJsonObject& values){config=values;persist();dirty=true;refreshKinds();}
  void associateWorkspaceField(QString name,int role){config["role"+QString::number(role)]=name;persist();refreshKinds();dirty=true;status->setText(QStringLiteral("已关联 %1，请点击作图").arg(roles().value(role)));}
  void invalidate(){dirty=true;++loadGeneration;++generation;if(stop)stop->store(true);if(isVisible())refreshTimer->start();}
  void enter(){refreshKinds();if(dirty||!current)reload();}
  ~Panel() override {if(stop)stop->store(true);for(auto* curve:yawDiffCurves){curve->detach();delete curve;}canvas->removeEventFilter(this);delete plot;delete yawDifference;}
};
}


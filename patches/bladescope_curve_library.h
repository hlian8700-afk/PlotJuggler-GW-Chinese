#pragma once
#include "bladescope_fit_xlsx.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QSet>
namespace BladeCurves {
inline QString columnName(int col){QString name;for(int n=col+1;n;n=(n-1)/26)name.prepend(QChar(ushort('A'+(n-1)%26)));return name;}
inline QString digest(const QJsonArray& points){return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(points).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());}
struct Import {QJsonArray curves;QStringList warnings;int duplicates=0;};
inline QString identity(QString name){return name.trimmed().simplified().toCaseFolded();}
inline QString vendor(const QString& model){
 for(const auto& name:QStringList{"金风","明阳","远景","中车","湘电","运达","三一"})if(model.startsWith(name))return name;
 const auto m=QRegularExpression("^[\\p{Han}]+").match(model);
 return m.hasMatch()?m.captured():"未分类";
}
inline Import parse(const QString& path){
 Import out;QSet<QString> seen;
 const auto sheets=BladeFitUI::readWorkbookRows(path,0);
 for(int sheet=0;sheet<sheets.size();++sheet){
  const auto& rows=sheets[sheet];
  for(int h=0;h<rows.size();++h){
   int wind=-1;
   for(int col=0;col<rows[h].size();++col){auto label=rows[h][col].toLower();label.remove(QRegularExpression("\\s+"));
    if(label=="风速(m/s)"||label=="wind(m/s)")wind=col;
   }
   if(wind<0)continue;
   const bool wide=h>0&&rows[h-1].value(wind).contains("设备型号");
   int end=h+1;
   for(;end<rows.size();++end){
    const auto label=rows[end].value(wind).toLower().remove(QRegularExpression("\\s+"));
    if(label=="风速(m/s)"||label=="wind(m/s)")break;
   }
   QStringList notes;
   for(int row=h+1;row<end;++row){bool numeric=false;rows[row].value(wind).toDouble(&numeric);
    if(!numeric&&!rows[row].value(wind).isEmpty())notes<<rows[row].join(" ").trimmed();
   }
   for(int col=0;col<rows[h].size();++col){
    if(col==wind)continue;
    const auto unit=rows[h][col].toLower().remove(QRegularExpression("\\s+"));
    if(!(unit.contains("功率")||unit.contains("power")))continue;
    if(!(unit.contains("kw")||unit.contains("mw"))){out.warnings<<QString("工作表%1 %2列：无法确认功率单位").arg(sheet+1).arg(columnName(col));continue;}
    QString model=wide?rows[h-1].value(col).trimmed():QFileInfo(path).completeBaseName();
    if(!wide)for(int r=0;r<h;++r)for(int c=0;c+1<rows[r].size();++c)
      if(rows[r][c].trimmed()=="机型"&&!rows[r][c+1].trimmed().isEmpty())model=rows[r][c+1].trimmed();
    if(model.isEmpty())continue;
    const QString key=identity(model);
    if(seen.contains(key)){++out.duplicates;out.warnings<<model+"：同名后续列 "+columnName(col)+" 已按规则忽略，保留第一列";continue;}
    // Claim first occurrence even if invalid; never silently replace it with a later duplicate.
    seen.insert(key);
    QJsonArray points;QString error;double previous=-1;int blanks=0;
    for(int row=h+1;row<end;++row){
     bool ok=false;const double v=rows[row].value(wind).toDouble(&ok);
     if(!ok)continue;
     const QString power=rows[row].value(col);if(power.isEmpty()){++blanks;continue;}
     bool valid=false;double p=power.toDouble(&valid);
     if(!valid||!std::isfinite(p)||!std::isfinite(v)||v<0||p<0||v<=previous){error=QString("%1%2：功率/风速无效或风速重复、乱序").arg(columnName(col)).arg(row+1);break;}
     if(unit.contains("mw"))p*=1000;
     points.append(QJsonArray{v,p});previous=v;
    }
    if(!error.isEmpty()||points.size()<2){out.warnings<<model+"："+(error.isEmpty()?"不足两个有效点":error);continue;}
    const auto hash=digest(points);
    out.curves.append(QJsonObject{{"id",key+"/"+hash},{"model",model},{"vendor",vendor(model)},{"points",points},{"hash",hash},
      {"source",QFileInfo(path).fileName()},{"column",columnName(col)},{"sheetIndex",sheet+1},{"imported",QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
      {"notes",notes.join("\n")},{"missing",blanks},{"status",notes.join(" ").contains("估算")?"含估算/假设，详见来源说明":"来源文件数据，待确认适用条件"}});
   }
   h=end-1;
  }
 }
 // Existing vertical workbooks with metadata blocks remain supported.
 if(out.curves.isEmpty()){
  auto old=BladeFitUI::readCurveSheet(path);
  if(old.header>=0){
   auto points=BladeFitUI::curvePoints(old);QString model=QFileInfo(path).completeBaseName();auto hash=digest(points);
   out.curves.append(QJsonObject{{"id",identity(model)+"/"+hash},{"model",model},{"vendor",vendor(model)},{"points",points},{"hash",hash},{"source",QFileInfo(path).fileName()},{"status","单曲线导入，适用条件请核对"}});
  }
 }
 if(out.curves.isEmpty())throw std::runtime_error(("未识别到有效功率曲线。"+out.warnings.join("；")).toUtf8().constData());
 return out;
}
inline QJsonArray merge(QJsonArray existing,const QJsonArray& incoming,int& added,int& unchanged){
 added=unchanged=0;
 for(const auto& item:incoming){
  const auto value=item.toObject();bool same=false;
  for(int i=0;i<existing.size();++i){auto old=existing[i].toObject();
   if(identity(old["model"].toString())==identity(value["model"].toString())&&old["hash"]==value["hash"]){
    same=true;QString notes=old["notes"].toString(),incomingNotes=value["notes"].toString();
    if(!incomingNotes.isEmpty()&&!notes.contains(incomingNotes))notes+=(notes.isEmpty()?QString():"\n")+incomingNotes;
    old["notes"]=notes;if(notes.contains("估算")||notes.contains("假设"))old["status"]="含估算/假设，详见来源说明";
    existing[i]=old;break;
   }
  }
  if(same)++unchanged;else{existing.append(item);++added;}
 }return existing;
}
inline QString path(){return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/power-curves.json";}
inline QJsonArray load(){
 QFile file(path());if(!file.exists())return {};
 if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("无法读取功率曲线库");
 QJsonParseError error;const auto doc=QJsonDocument::fromJson(file.readAll(),&error);
 if(error.error!=QJsonParseError::NoError||!doc.isObject()||doc.object()["version"].toInt()!=1||!doc.object()["curves"].isArray())throw std::runtime_error("曲线库文件损坏，未覆盖；请恢复备份");
 const auto curves=doc.object()["curves"].toArray();
 for(const auto& item:curves){
  const auto c=item.toObject();const auto points=c["points"].toArray();double previous=-1;
  if(c["model"].toString().isEmpty()||points.size()<2||c["hash"].toString()!=digest(points))throw std::runtime_error("曲线库条目损坏，禁止覆盖");
  for(const auto& pt:points){const auto a=pt.toArray();
   if(a.size()!=2||!a[0].isDouble()||!a[1].isDouble()||!std::isfinite(a[0].toDouble())||!std::isfinite(a[1].toDouble())||a[0].toDouble()<=previous||a[0].toDouble()<0||a[1].toDouble()<0)throw std::runtime_error("曲线库数值损坏");
   previous=a[0].toDouble();
  }
 }
 return curves;
}
inline void save(const QJsonArray& curves){
 QDir().mkpath(QFileInfo(path()).absolutePath());QSaveFile file(path());
 if(!file.open(QIODevice::WriteOnly))throw std::runtime_error("无法保存功率曲线库");
 const auto bytes=QJsonDocument(QJsonObject{{"version",1},{"curves",curves}}).toJson();
 if(file.write(bytes)!=bytes.size()||!file.commit())throw std::runtime_error("保存曲线库失败，原库保留");
}
}

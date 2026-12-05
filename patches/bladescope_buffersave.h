#pragma once
#include <QtCore>
#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>
namespace BladeBufferSave {
constexpr qint64 maxLine=4*1024*1024;
struct Header {QStringList fields;QString activeTime;bool recognized=false;};
struct Timing {enum Unit{Samples,Milliseconds,Seconds};Unit unit=Samples;double periodMs=10;double zeroUtc=0;bool confirmed=false;};
struct Audit {quint64 rows=0,gapIntervals=0;double first=0,last=0;};
inline void require(bool valid,const QString& message){if(!valid)throw std::runtime_error(message.toUtf8().constData());}
inline Header header(QFile& file){
 Header result;bool magic=false;
 for(int line=0;line<256&&!file.atEnd();++line){auto bytes=file.readLine(maxLine);require(bytes.size()<maxLine-1||bytes.endsWith('\n'),"buffersave 表头行过长");if(line==0&&bytes.startsWith("\xef\xbb\xbf"))bytes.remove(0,3);const auto text=QString::fromUtf8(bytes).trimmed();require(!text.contains(QChar(0xfffd)),"buffersave 必须是有效 UTF-8 文本");
  if(line==0)magic=text.startsWith('#')&&text.contains("buffersave version",Qt::CaseInsensitive);
  if(!magic)return result;
  const auto match=QRegularExpression("(?:^|;)ActiveTime:([^;]+)").match(text);if(match.hasMatch())result.activeTime=match.captured(1).trimmed();
  if(!text.startsWith("#Time;",Qt::CaseInsensitive))continue;result.fields=text.mid(1).split(';');for(auto& field:result.fields)field=field.trimmed();
  require(result.fields.size()>1,"buffersave 缺少测点列");QSet<QString> unique;for(const auto& field:result.fields){require(!field.isEmpty()&&!unique.contains(field),"buffersave 表头为空或重复，未静默合并");unique.insert(field);}result.recognized=true;return result;
 }return result;
}
inline double timestamp(double raw,const Timing& timing){
 require(timing.unit==Timing::Samples||timing.unit==Timing::Milliseconds||timing.unit==Timing::Seconds,"buffersave 时间单位无效");require(timing.confirmed,"请先确认 buffersave 时间单位、采样周期与零点时间");require(std::isfinite(timing.zeroUtc)&&std::isfinite(raw),"buffersave 时间值非有限数");require(std::isfinite(timing.periodMs)&&timing.periodMs>0,"采样周期必须大于零");const double scale=timing.unit==Timing::Samples?timing.periodMs/1000.:timing.unit==Timing::Milliseconds?.001:1.;const auto value=timing.zeroUtc+raw*scale;require(std::isfinite(value),"buffersave 时间换算溢出");return value;
}
inline Audit read(QFile& file,const Header& source,const Timing& timing,const QVector<int>& columns,const std::atomic_bool& cancelled,const std::function<void(double,const QVector<double>&)>& consume){
 require(source.recognized,"不是 buffersave 表头");timestamp(0,timing);for(auto column:columns)require(column>0&&column<source.fields.size(),"buffersave 测点列无效");Audit audit;double previous=-std::numeric_limits<double>::infinity();
 while(!file.atEnd()){
  if(cancelled)return {};const auto bytes=file.readLine(maxLine);require(bytes.size()<maxLine-1||bytes.endsWith('\n'),"buffersave 数据行过长");const auto line=QString::fromUtf8(bytes).trimmed();require(!line.contains(QChar(0xfffd)),"buffersave 数据存在无效 UTF-8 字符");if(line.isEmpty())continue;
  auto cells=line.split(';');require(cells.size()==source.fields.size(),QString("buffersave 数据记录 %1 列数不一致：预期 %2，实际 %3").arg(audit.rows+1).arg(source.fields.size()).arg(cells.size()));bool ok=false;const double raw=cells[0].toDouble(&ok);require(ok&&std::isfinite(raw),QString("buffersave 数据记录 %1 时间无效").arg(audit.rows+1));
  require(raw>previous,"buffersave 时间重复或倒序，未排序/去重");if(timing.unit==Timing::Samples)require(std::floor(raw)==raw,"采样序号含小数，请核对时间单位");const auto time=timestamp(raw,timing);if(audit.rows){require(time>audit.last,"采样时间精度超出当前浮点时间轴能力，请核对采样周期");const double expected=timing.unit==Timing::Samples?1.:timing.unit==Timing::Milliseconds?timing.periodMs:timing.periodMs/1000.;if(raw-previous>expected*(1+1e-6))++audit.gapIntervals;}else audit.first=time;previous=raw;audit.last=time;++audit.rows;
  QVector<double> values;values.reserve(columns.size());for(auto column:columns){const auto value=cells[column].toDouble(&ok);values.append(ok&&std::isfinite(value)?value:std::numeric_limits<double>::quiet_NaN());}consume(time,values);
 }
 require(file.error()==QFileDevice::NoError,"buffersave 文件读取失败");require(audit.rows>0,"buffersave 没有有效数据记录");return audit;
}
inline QDateTime suggestedZero(const QString& path,const Header& source){
 // Filename/ActiveTime are suggestions only; neither establishes a time zone or sample period.
 const auto name=QRegularExpression("^B(\\d{2})(\\d{2})(\\d{2})_\\d{4}_").match(QFileInfo(path).fileName());const auto time=QRegularExpression("^(\\d{2})(\\d{2})(\\d{2})(?:\\.(\\d{1,3}))?$").match(source.activeTime);
 if(!name.hasMatch()||!time.hasMatch())return {};const QDate date(2000+name.captured(1).toInt(),name.captured(2).toInt(),name.captured(3).toInt());const QTime clock(time.captured(1).toInt(),time.captured(2).toInt(),time.captured(3).toInt(),time.captured(4).leftJustified(3,'0').toInt());return QDateTime(date,clock,Qt::UTC);
}
}

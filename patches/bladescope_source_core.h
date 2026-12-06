#pragma once
#include <QtCore>
#include <QtSql>
#include <atomic>
#include <cmath>
#include <limits>
#include <functional>
#include <algorithm>
#include "bladescope_buffersave.h"
namespace BladeSource {
inline void check(bool ok,const QString& why){if(!ok)throw std::runtime_error(why.toUtf8().constData());}
inline void stop(const std::atomic_bool* flag){if(flag&&flag->load())throw std::runtime_error("已取消");}
inline QStringList vendors(){return {"金风","明阳","中车","远景"};}
struct Settings {QString vendor="金风";int utcOffset=28800;};
inline Settings settings(){QSettings s;Settings x;x.vendor=s.value("BladeScope/source/vendor","金风").toString();if(!vendors().contains(x.vendor))x.vendor="金风";x.utcOffset=s.value("BladeScope/source/utcOffset",28800).toInt();return x;}
inline void saveSettings(const Settings& x){check(vendors().contains(x.vendor)&&std::abs(x.utcOffset)<=14*3600,"数据源设置无效");QSettings s;s.setValue("BladeScope/source/vendor",x.vendor);s.setValue("BladeScope/source/utcOffset",x.utcOffset);}
struct Column {QString key,raw,cn,unit,kind="recording";int index=-1;};
struct Probe {QString path,format,vendor,codec="UTF-8";QStringList headers;QVector<Column> columns;QMap<QString,QStringList> tableHeaders;QMap<QString,QString> metadata;QDate date;int skip=0;bool known=false;};
struct Options {int utcOffset=28800;QDate date;QSet<QString> selected;bool all=true,confirmed=false,validOnly=false;BladeBufferSave::Timing timing;int maxPoints=30000000;double from=-std::numeric_limits<double>::infinity(),until=std::numeric_limits<double>::infinity();bool boundaries=false,numericMilliseconds=false;};
struct Point {double t=0,y=0;};
struct Series {Column column;QVector<Point> points;quint64 valid=0,missing=0,duplicates=0;double minStep=std::numeric_limits<double>::infinity(),maxStep=0;};
struct Event {double time=0;QString kind,name,state,raw;qint64 row=0;int atom=0;};
struct Result {Probe source;Options options;QMap<QString,Series> series;QVector<Event> events;QStringList rejected;QJsonObject counts;quint64 rejectedCount=0,rows=0,eventCount=0;bool cancelled=false;double start=std::numeric_limits<double>::infinity(),end=-std::numeric_limits<double>::infinity();};
inline QString columnKey(QString raw,int index){return raw.isEmpty()?QString("column_%1").arg(index+1):raw;}
inline QStringList cells(const QString& line,bool* incomplete=nullptr){
 QStringList out;QString value;bool quoted=false,closed=false;
 for(int i=0;i<line.size();++i){const auto c=line[i];if(quoted){if(c=='"'){if(i+1<line.size()&&line[i+1]=='"'){value+='"';++i;}else{quoted=false;closed=true;}}else value+=c;continue;}
  if(c=='"'){check(value.isEmpty()&&!closed,"CSV 引号位置无效");quoted=true;}else if(c==','){out<<value;value.clear();closed=false;}else{check(!closed||c.isSpace(),"CSV 闭引号之后有非法字符");if(!closed)value+=c;}}
 if(incomplete)*incomplete=quoted;else check(!quoted,"CSV 引号未闭合");out<<value;return out;
}
class Rows {QFile file;QTextStream stream;qint64 line=0;
public:
 Rows(QString path,QString codec):file(path),stream(&file){check(file.open(QIODevice::ReadOnly),"无法打开数据文件");check(file.size()<=2LL*1024*1024*1024,"文件超过2 GiB单文件限制");stream.setCodec(codec.toLatin1().constData());stream.setAutoDetectUnicode(true);}
 qint64 number()const{return line;}
 bool atEnd()const{return stream.atEnd();}
 QString raw(){auto s=stream.readLine(4*1024*1024+1);++line;check(s.size()<=4*1024*1024,"单条CSV记录过长");check(!s.contains(QChar(0xfffd)),QString("第%1行编码无效").arg(line));if(line==1&&s.startsWith(QChar(0xfeff)))s.remove(0,1);return s;}
 QStringList next(const std::atomic_bool* cancel=nullptr){stop(cancel);QString text=raw();bool more=false;auto row=cells(text,&more);while(more&&!stream.atEnd()){stop(cancel);text+='\n'+raw();check(text.size()<=4*1024*1024,"跨行CSV记录过长");row=cells(text,&more);}check(!more,"文件末尾CSV引号未闭合");return row;}
};
inline QString encoding(QFile& f){const auto b=f.peek(65536);if(b.startsWith(QByteArray::fromHex("fffe")))return "UTF-16LE";if(b.startsWith(QByteArray::fromHex("feff")))return "UTF-16BE";for(int trim=0;trim<4&&trim<b.size();++trim){QTextCodec::ConverterState st;QTextCodec::codecForName("UTF-8")->toUnicode(b.constData(),b.size()-trim,&st);if(st.invalidChars==0)return "UTF-8";}return "GB18030";}
inline QString tidyChinese(QString raw,QString* unit=nullptr){if(raw.endsWith(" null"))return raw.left(raw.size()-5).trimmed();const int sep=raw.lastIndexOf(' ');if(sep>0){const auto tail=raw.mid(sep+1);if(QStringList{"kW","kVAr","V","A","Hz","℃","°","rpm","m/s","MPa","bar","%","kWh","N·m"}.contains(tail)){if(unit)*unit=tail;return raw.left(sep).trimmed();}}return raw;}
inline void addColumns(Probe& p,const QStringList& raw,const QStringList& cn,int time,int end,QString prefix={},QString kind="recording"){
 QSet<QString> seen;for(int i=0;i<end;++i){if(i==time)continue;Column c;c.raw=raw[i].trimmed();c.cn=cn.value(i).trimmed();c.index=i;c.kind=kind;c.key=prefix+columnKey(c.raw,i);if(seen.contains(c.key))c.key+=QString(" [列%1]").arg(i+1);check(!seen.contains(c.key),"无法生成唯一字段身份");seen.insert(c.key);if(p.format=="crrc-history")c.cn=tidyChinese(c.raw,&c.unit);p.columns<<c;}
}
inline void metadataLine(QMap<QString,QString>& m,QString line){auto i=line.indexOf(':');if(i>0)m[line.left(i).trimmed()]=line.mid(i+1).trimmed();}
inline Probe probe(QString path){
 Probe p;p.path=QFileInfo(path).absoluteFilePath();QFile f(path);check(f.open(QIODevice::ReadOnly),"无法打开文件");auto magic=f.peek(16);
 if(magic.startsWith("SQLite format 3")){
  const auto name=QUuid::createUuid().toString();{auto db=QSqlDatabase::addDatabase("QSQLITE",name);db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=2000");db.setDatabaseName(path);check(db.open(),"SQLite文件无法打开");for(const auto& table:db.tables()){QSqlQuery q(db);QString safe=table;safe.replace('"',"\"\"");check(q.exec("PRAGMA table_info(\""+safe+"\")"),"无法读取数据表结构");QStringList fields;while(q.next())fields<<q.value(1).toString();if(!fields.contains("WTUR.Tm.Rw.Dt"))continue;p.tableHeaders[table]=fields;for(int i=0;i<fields.size();++i)if(fields[i]!="WTUR.Tm.Rw.Dt"&&fields[i]!="checkcode")p.columns.append({table+"/"+fields[i],fields[i],{}, {},"recording",i});}db.close();}QSqlDatabase::removeDatabase(name);
  if(!p.columns.isEmpty()){p.format="goldwind-sqlite";p.vendor="金风";p.known=true;}return p;
 }
 p.codec=encoding(f);Rows rows(path,p.codec);QString first=rows.raw();
 if(first.startsWith("#BladeScopeSource,")){
  const auto marker=cells(first);check(marker.size()>=5&&vendors().contains(marker[1]),"BladeScope导出标记无效");p.vendor=marker[1];p.format="bladescope-export";p.metadata["original_format"]=marker[2];p.metadata["stream"]=marker[4];auto a=rows.next(),b=rows.next();check(a.size()==b.size()&&a.size()>1,"导出文件双表头不一致");p.headers=marker[3]=="cn-first"?b:a;auto cn=marker[3]=="cn-first"?a:b;p.skip=3;p.known=true;addColumns(p,p.headers,cn,0,p.headers.size());if(marker[2]=="goldwind-ofile"){for(auto& c:p.columns)c.kind=marker[4]=="M"?"statistic":"snapshot";}return p;
 }
 if(first.contains("buffersave version",Qt::CaseInsensitive)){
  check(f.seek(0),"无法重置文件");auto h=BladeBufferSave::header(f);check(h.recognized,"buffersave缺少#Time表头");p.format="goldwind-buffersave";p.vendor="金风";p.headers=h.fields;p.metadata["ActiveTime"]=h.activeTime;p.known=true;addColumns(p,h.fields,{},0,h.fields.size());return p;
 }
 if(first.trimmed().startsWith("## O_file")){
  p.format="goldwind-ofile";p.vendor="金风";p.known=true;p.metadata["version"]=first.trimmed();auto date=QRegularExpression("^O(\\d{8})").match(QFileInfo(path).fileName());p.date=QDate::fromString(date.captured(1),"yyyyMMdd");
  while(!rows.atEnd()&&rows.number()<256){auto row=rows.next();if(row.isEmpty())continue;const auto type=row[0].trimmed();if(type=="C"){for(int i=1;i<row.size();++i){int at=row[i].indexOf('=');if(at>0)p.metadata[row[i].left(at).trimmed()]=row[i].mid(at+1).trimmed();}continue;}if(row.size()<2||!QStringList{"Time","Tm"}.contains(row[1].trimmed()))continue;while(!row.empty()&&row.last().isEmpty())row.removeLast();p.tableHeaders[type]=row;
   if(type=="M"){for(int i=2;i<row.size();){const auto field=row[i];check(field!="Max"&&field!="Min","M极值字段缺少所属测点");bool triple=i+2<row.size()&&row[i+1]=="Max"&&row[i+2]=="Min";for(int k=0;k<(triple?3:1);++k){auto suffix=k==0?"value":k==1?"max":"min";Column c;c.key="M/"+field+"/"+suffix;c.raw=c.key;c.kind=triple?"statistic":"counter";c.index=i+k;p.columns<<c;}i+=triple?3:1;}}
   else if(QStringList{"I","E","W","F"}.contains(type)){for(int i=2;i<qMin(12,row.size());++i)p.columns.append({type+"/"+row[i],type+"/"+row[i],{}, {},"snapshot",i});}
   if(p.tableHeaders.contains("M")&&p.tableHeaders.contains("I")&&p.tableHeaders.contains("E")&&p.tableHeaders.contains("W")&&p.tableHeaders.contains("F"))break;
  }check(!p.columns.isEmpty(),"O_file没有可识别的分类表头");return p;
 }
 // Vendor metadata must be skipped before CSV quote interpretation.
 if(first.startsWith("WindParkName:")){p.vendor="明阳";p.format="mingyang-tr";metadataLine(p.metadata,first);for(int i=1;i<256&&!rows.atEnd();++i){auto line=rows.raw();if(line.startsWith("TimeStamp,")){p.headers=cells(line);p.skip=int(rows.number());break;}metadataLine(p.metadata,line);}check(!p.headers.empty(),"未找到TimeStamp表头");}
 else{
  if(!first.startsWith("PlcTime,")&&!first.startsWith("时间,")&&!(first.contains("turbid")&&first.contains("rectime")))return p;p.headers=cells(first);if(p.headers.size()<2)return p;auto second=rows.next();
  if(p.headers[0]=="PlcTime"&&second.value(0)=="Time"){p.vendor="远景";p.format="envision-dual";check(second.size()==p.headers.size(),"远景两行表头列数不一致");p.skip=2;int end=p.headers.size();while(end>1&&p.headers[end-1].isEmpty()&&second[end-1].isEmpty())--end;addColumns(p,p.headers,second,0,end);}
  else if(p.headers[0]=="时间"&&second.value(0)=="dt"){p.vendor="中车";p.format="crrc-dual";check(second.size()==p.headers.size(),"中车两行表头列数不一致");const auto cn=p.headers;p.headers=second;p.skip=2;addColumns(p,p.headers,cn,0,p.headers.size());}
  else if(p.headers.contains("turbid")&&p.headers.contains("rectime")){p.vendor="明阳";p.format="mingyang-scada";p.skip=1;addColumns(p,p.headers,{},p.headers.indexOf("rectime"),p.headers.size());p.columns.erase(std::remove_if(p.columns.begin(),p.columns.end(),[](const Column& c){return c.raw=="turbid";}),p.columns.end());}
  else if(p.headers[0]=="时间"){p.vendor="中车";p.format="crrc-history";p.skip=1;addColumns(p,p.headers,p.headers,0,p.headers.size());}else return p;
 }
 if(p.format=="mingyang-tr"){int end=p.headers.size();while(end>1&&p.headers[end-1].isEmpty())--end;addColumns(p,p.headers,{},0,end);}p.known=true;return p;
}
inline double time(QString text,const Options& options,bool clock=false){
 text=text.trimmed();QDateTime dt;if(clock){check(options.date.isValid(),"O_file需要确认日期");QTime tm=QTime::fromString(text,"HH:mm:ss.zzz");if(!tm.isValid())tm=QTime::fromString(text,"HH:mm:ss");check(tm.isValid(),"日内时间格式无效");dt=QDateTime(options.date,tm,Qt::UTC);return dt.toMSecsSinceEpoch()/1000.-options.utcOffset;}
 bool numeric=false;const double raw=text.toDouble(&numeric);if(numeric){check(std::isfinite(raw),"数字时间不是有限值");return options.numericMilliseconds?raw/1000.:raw;}
 for(const auto& format:QStringList{"yyyy-MM-dd-HH:mm:ss.zzz","yyyy-MM-dd HH:mm:ss.zzz","yyyy-MM-dd HH:mm:ss"}){dt=QDateTime::fromString(text,format);if(dt.isValid()){dt.setTimeSpec(Qt::UTC);return dt.toMSecsSinceEpoch()/1000.-options.utcOffset;}}
 dt=QDateTime::fromString(text,Qt::ISODateWithMs);if(!dt.isValid())dt=QDateTime::fromString(text,Qt::ISODate);check(dt.isValid(),"无法识别时间："+text.left(80));if(!text.endsWith('Z',Qt::CaseInsensitive)&&!QRegularExpression("[+-]\\d{2}:?\\d{2}$").match(text).hasMatch()){dt.setTimeSpec(Qt::UTC);return dt.toMSecsSinceEpoch()/1000.-options.utcOffset;}return dt.toMSecsSinceEpoch()/1000.;
}
inline double number(QString text){text=text.trimmed();if(text.isEmpty()||text=="-"||text.compare("null",Qt::CaseInsensitive)==0||text.compare("nan",Qt::CaseInsensitive)==0)return std::numeric_limits<double>::quiet_NaN();if(text.compare("true",Qt::CaseInsensitive)==0)return 1;if(text.compare("false",Qt::CaseInsensitive)==0)return 0;bool ok=false;double value=text.toDouble(&ok);check(ok&&std::isfinite(value),"非数值测点内容："+text.left(60));return value;}
inline Result read(const Probe& p,const Options& options,const std::atomic_bool* cancel=nullptr){
 check(p.known&&options.confirmed,"格式或时间设置未确认");check(std::abs(options.utcOffset)<=14*3600&&options.maxPoints>0&&options.from<=options.until,"时间偏移或样本限制无效");Result out;out.source=p;out.options=options;int total=0;QMap<QString,Point> beforeWindow,afterWindow;auto observe=[&](double t){out.start=std::min(out.start,t);out.end=std::max(out.end,t);};for(const auto& column:p.columns)if(options.all||options.selected.contains(column.key))out.series[column.key].column=column;
 auto push=[&](const Column& column,double t,double y){auto it=out.series.find(column.key);if(it==out.series.end())return;if(t<options.from){if(options.boundaries)beforeWindow[column.key]={t,y};return;}if(t>options.until){if(options.boundaries&&!afterWindow.contains(column.key))afterWindow[column.key]={t,y};return;}check(++total<=options.maxPoints,"所选测点累计超过样本上限，请减少测点或缩小输入文件");auto& s=it.value();if(!s.points.isEmpty()){const auto dt=t-s.points.last().t;check(dt>=0,"同一测点时间倒序，未静默排序");if(dt==0)++s.duplicates;else{s.minStep=std::min(s.minStep,dt);s.maxStep=std::max(s.maxStep,dt);}}s.points.append({t,y});if(std::isfinite(y))++s.valid;else ++s.missing;};
 auto finish=[&]{if(options.boundaries)for(auto i=out.series.begin();i!=out.series.end();++i){if(beforeWindow.contains(i.key()))i->points.prepend(beforeWindow[i.key()]);if(afterWindow.contains(i.key()))i->points.append(afterWindow[i.key()]);}return out;};
 auto reject=[&](qint64 row,const QString& error){++out.rejectedCount;if(out.rejected.size()<200)out.rejected<<QString("记录%1：%2").arg(row).arg(error);if(!options.validOnly)throw std::runtime_error(out.rejected.last().toUtf8().constData());};
 auto event=[&](Event e){++out.eventCount;if(e.time<options.from||e.time>options.until)return;check(out.events.size()<200000,"事件项超过20万上限，请分文件读取");out.events<<std::move(e);};
 auto count=[&](QString type){out.counts[type]=out.counts[type].toDouble()+1;};
 if(p.format=="goldwind-buffersave"){
  QFile file(p.path);check(file.open(QIODevice::ReadOnly),"无法打开buffersave文件");auto h=BladeBufferSave::header(file);QVector<int> indices;QVector<Column> columns;for(const auto& c:p.columns)if(out.series.contains(c.key)){indices<<c.index;columns<<c;}std::atomic_bool local{false};auto audit=BladeBufferSave::read(file,h,options.timing,indices,cancel?*cancel:local,[&](double t,const QVector<double>& values){++out.rows;observe(t);for(int i=0;i<values.size();++i)push(columns[i],t,values[i]);});out.counts["gap_intervals"]=double(audit.gapIntervals);stop(cancel);return finish();
 }
 if(p.format=="goldwind-sqlite"){
  const auto connection=QUuid::createUuid().toString();try{{auto db=QSqlDatabase::addDatabase("QSQLITE",connection);db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=2000");db.setDatabaseName(p.path);check(db.open(),"无法打开SQLite");for(auto table=p.tableHeaders.begin();table!=p.tableHeaders.end();++table){QVector<Column> columns;for(const auto& c:p.columns)if(c.key.startsWith(table.key()+"/")&&out.series.contains(c.key))columns<<c;if(columns.empty())continue;auto quote=[](QString n){n.replace('"',"\"\"");return '"'+n+'"';};QStringList fields{quote("WTUR.Tm.Rw.Dt")};for(const auto& c:columns)fields<<quote(c.raw);QSqlQuery query(db);query.setForwardOnly(true);check(query.exec("SELECT "+fields.join(',')+" FROM "+quote(table.key())+" ORDER BY "+quote("WTUR.Tm.Rw.Dt")),"SQLite读取失败");while(query.next()){stop(cancel);const auto t=time(query.value(0).toString(),options);observe(t);QVector<double> values;for(int i=0;i<columns.size();++i)values<<number(query.value(i+1).isNull()?QString():query.value(i+1).toString());for(int i=0;i<columns.size();++i)push(columns[i],t,values[i]);++out.rows;}check(!query.lastError().isValid(),"SQLite读取中断");}db.close();}QSqlDatabase::removeDatabase(connection);}catch(...){QSqlDatabase::removeDatabase(connection);throw;}return finish();
 }
 Rows rows(p.path,p.codec);for(int i=0;i<p.skip;++i)rows.raw();
 while(!rows.atEnd()){
  stop(cancel);QStringList row;try{row=rows.next(cancel);if(row.size()==1&&row[0].trimmed().isEmpty())continue;if(row.size()==1&&row[0].trimmed()=="//END")break;
   if(p.format=="goldwind-ofile"){
    const auto type=row.value(0).trimmed();if(type.startsWith("##")||type=="C")continue;if(row.size()>1&&QStringList{"Time","Tm"}.contains(row[1].trimmed()))continue;
    check(p.tableHeaders.contains(type),"未知O_file类别："+type);const auto t=time(row.value(1),options,true);QVector<Column> columns;QVector<double> values;
    if(type=="M"){const auto expected=p.tableHeaders[type].size();while(row.size()>expected&&row.last().isEmpty())row.removeLast();check(row.size()==expected,"M统计列数不一致");for(const auto& c:p.columns)if(c.key.startsWith("M/")&&out.series.contains(c.key)){columns<<c;values<<number(row[c.index]);}}
    else{check(row.size()>=14,"事件固定前缀字段不完整");for(const auto& c:p.columns)if(c.key.startsWith(type+"/")&&out.series.contains(c.key)){columns<<c;values<<number(row[c.index]);}}
    // Validate the complete numeric row before publishing any of its points.
    check(t<options.from||t>options.until||total+columns.size()<=options.maxPoints,"所选测点累计超过样本上限，请减少测点");for(int i=0;i<columns.size();++i){auto& s=out.series[columns[i].key];check(s.points.isEmpty()||t>=s.points.last().t,"同一数据流时间倒序");}for(int i=0;i<columns.size();++i)push(columns[i],t,values[i]);
    if(type!="M"){QStringList tail=row.mid(13);if(!tail.empty()&&tail.last().isEmpty())tail.removeLast();if(!row[12].trimmed().isEmpty())event({t,type+"/Data",{}, {},row[12],rows.number(),-1});for(int atom=0;atom<tail.size();++atom){const auto raw=tail[atom].trimmed();if(raw.isEmpty())continue;QString name=raw,state,kind=type;const auto status=QRegularExpression("^(.*) (On|Off)$").match(raw);if(raw.startsWith("Data="))kind="payload";else if(status.hasMatch()){name=status.captured(1);state=status.captured(2);kind="action";}else{const auto code=QRegularExpression("^(\\d+)<([^>]+)>(.*)$").match(raw);if(code.hasMatch()){name=code.captured(1);state=code.captured(2);kind=type+"/code";}}event({t,kind,name,state,raw,rows.number(),atom});}}
    ++out.rows;observe(t);count(type);continue;
   }
   while(row.size()>p.headers.size()&&row.last().isEmpty())row.removeLast();check(row.size()==p.headers.size(),"数据列数与表头不一致");const int ti=p.format=="mingyang-scada"?p.headers.indexOf("rectime"):0;const double t=time(row[ti],options);QVector<Column> columns;QVector<double> values;
   if(p.format=="mingyang-scada"){const auto unit=row[p.headers.indexOf("turbid")].trimmed();auto old=out.source.metadata.value("turbid");check(old.isEmpty()||old==unit,"同文件出现多个机组，请按机组拆分后导入");out.source.metadata["turbid"]=unit;}
   for(const auto& c:p.columns)if(out.series.contains(c.key)){columns<<c;values<<number(row[c.index]);}check(t<options.from||t>options.until||total+columns.size()<=options.maxPoints,"所选测点累计超过样本上限，请减少测点");for(const auto& c:columns){const auto& points=out.series[c.key].points;check(points.empty()||t>=points.last().t,"时间倒序，未静默排序");}for(int i=0;i<columns.size();++i)push(columns[i],t,values[i]);++out.rows;observe(t);
  }catch(const std::exception& e){stop(cancel);reject(rows.number(),QString::fromUtf8(e.what()));}
 }
 check(out.rows>0||out.eventCount>0,"没有可导入记录");stop(cancel);return finish();
}
inline QString id(const Probe& p,const QString& key){const auto assigned=QJsonDocument::fromJson(p.metadata.value("series_ids").toUtf8()).object();if(assigned.contains(key))return assigned[key].toString();return p.vendor+"/"+p.format+"/"+p.metadata.value("source_id",QString::fromLatin1(QCryptographicHash::hash(p.path.toUtf8(),QCryptographicHash::Sha256).toHex().left(12)))+"/"+key;}
inline QString summary(const Result& r){quint64 valid=0,missing=0,duplicates=0;int noData=0;for(const auto& s:r.series){valid+=s.valid;missing+=s.missing;duplicates+=s.duplicates;if(!s.valid)++noData;}return QString("%1 / %2：%3条记录，%4个字段；有效值%5，缺测%6，无有效值通道%7；通道内重复时间%8；事件项%9；拒绝%10。").arg(r.source.vendor).arg(r.source.format).arg(r.rows).arg(r.series.size()).arg(valid).arg(missing).arg(noData).arg(duplicates).arg(r.eventCount).arg(r.rejectedCount);}
inline QJsonObject audit(const Result& r){QJsonArray columns;for(const auto& s:r.series)columns.append(QJsonObject{{"key",s.column.key},{"raw",s.column.raw},{"cn",s.column.cn},{"unit",s.column.unit},{"kind",s.column.kind},{"valid",double(s.valid)},{"missing",double(s.missing)},{"duplicates",double(s.duplicates)},{"min_step",std::isfinite(s.minStep)?QJsonValue(s.minStep):QJsonValue()},{"max_step",s.maxStep}});QJsonObject meta;for(auto i=r.source.metadata.begin();i!=r.source.metadata.end();++i)meta[i.key()]=i.value();return {{"format","bladescope.source.v1"},{"path",r.source.path},{"source_id",r.source.metadata.value("source_id",QString::fromLatin1(QCryptographicHash::hash(r.source.path.toUtf8(),QCryptographicHash::Sha256).toHex().left(12)))},{"vendor",r.source.vendor},{"subformat",r.source.format},{"codec",r.source.codec},{"utc_offset",r.options.utcOffset},{"date",r.options.date.toString(Qt::ISODate)},{"rows",double(r.rows)},{"start_utc",std::isfinite(r.start)?QDateTime::fromMSecsSinceEpoch(qRound64(r.start*1000),Qt::UTC).toString(Qt::ISODateWithMs):QString()},{"end_utc",std::isfinite(r.end)?QDateTime::fromMSecsSinceEpoch(qRound64(r.end*1000),Qt::UTC).toString(Qt::ISODateWithMs):QString()},{"counts",r.counts},{"rejected",double(r.rejectedCount)},{"issues",QJsonArray::fromStringList(r.rejected)},{"metadata",meta},{"columns",columns},{"buffer_unit",int(r.options.timing.unit)},{"buffer_period_ms",r.options.timing.periodMs},{"buffer_zero_utc",r.options.timing.zeroUtc}};}
}

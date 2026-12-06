#pragma once
#include "bladescope_source_ui.h"
#include <PlotJuggler/plotdata.h>
namespace BladeSourceUI {
inline void allocateIds(BladeSource::Result& result,const std::unordered_set<std::string>& existing,const QString& prefix={}){
 auto assigned=QJsonDocument::fromJson(result.source.metadata.value("series_ids").toUtf8()).object();QSet<QString> used;const auto labels=BladeSourceLabels::all();
 for(const auto& series:result.series){if(assigned.contains(series.column.key)){used.insert(assigned[series.column.key].toString());continue;}auto key=series.column.raw;const auto full=prefix.isEmpty()?key:prefix+"/"+key;const auto previous=labels.value(full).toMap();const bool own=previous.value("source").toString()==result.source.path&&previous.value("source_key").toString()==series.column.key;
 if(key.isEmpty()||used.contains(key)||(existing.count(full.toStdString())&&!own)){key=BladeSource::id(result.source,series.column.key);int suffix=2;const auto base=key;while(used.contains(key))key=base+QString(" [%1]").arg(suffix++);}used.insert(key);assigned[series.column.key]=key;}
 result.source.metadata["series_ids"]=QString::fromUtf8(QJsonDocument(assigned).toJson(QJsonDocument::Compact));
}
inline PJ::PlotDataMapRef numericData(const BladeSource::Result& result,const QString& prefix={}){
 PJ::PlotDataMapRef data;for(const auto& series:result.series){if(!series.valid)continue;auto& out=data.addNumeric((prefix.isEmpty()?BladeSource::id(result.source,series.column.key):prefix+"/"+BladeSource::id(result.source,series.column.key)).toStdString())->second;for(const auto& p:series.points)if(std::isfinite(p.y))out.pushBack({p.t,p.y});}return data;
}
}

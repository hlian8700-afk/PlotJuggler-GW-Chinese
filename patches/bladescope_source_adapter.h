#pragma once
#include "bladescope_source_ui.h"
#include <PlotJuggler/plotdata.h>
namespace BladeSourceUI {
inline PJ::PlotDataMapRef numericData(const BladeSource::Result& result,const QString& prefix={}){
 PJ::PlotDataMapRef data;for(const auto& series:result.series){if(!series.valid)continue;auto& out=data.addNumeric((prefix+BladeSource::id(result.source,series.column.key)).toStdString())->second;for(const auto& p:series.points)if(std::isfinite(p.y))out.pushBack({p.t,p.y});}return data;
}
}

#pragma once
#include <QCoreApplication>
#include <QVariantMap>
#include <QPainter>
#include <qwt_plot_curve.h>
#include <qwt_scale_map.h>
#include <qwt_symbol.h>
#include <algorithm>
#include <functional>
namespace BladeSourcePlot {
class Curve:public QwtPlotCurve {
 QString key;std::function<double()> offsetGetter;
 void part(QPainter* painter,const QwtScaleMap& x,const QwtScaleMap& y,const QRectF& rect,int from,int to)const{
  if(to<from)return;QwtPlotCurve::drawSeries(painter,x,y,rect,from,to);if(from==to){auto point=sample(from);painter->save();painter->setPen(pen());painter->setBrush(pen().color());painter->drawEllipse(QPointF(x.transform(point.x()),y.transform(point.y())),2,2);painter->restore();}
 }
public:
 explicit Curve(const QString& name):QwtPlotCurve(name),key(name){}
 void setOffsetGetter(std::function<double()> getter){offsetGetter=std::move(getter);}
 void drawSeries(QPainter* painter,const QwtScaleMap& x,const QwtScaleMap& y,const QRectF& rect,int from,int to)const override{
  const auto labels=QCoreApplication::instance()->property("bladeScopeSourceLabels").toMap();if(!labels.contains(key)){QwtPlotCurve::drawSeries(painter,x,y,rect,from,to);return;}if(!dataSize())return;if(to<0)to=int(dataSize())-1;from=std::max(0,from);to=std::min(to,int(dataSize())-1);if(from>to)return;
  const auto kind=labels.value(key).toMap().value("kind").toString();if(kind=="statistic"||kind=="counter"){const double lo=std::min(x.s1(),x.s2()),hi=std::max(x.s1(),x.s2());int left=0,right=int(dataSize());while(left<right){int mid=left+(right-left)/2;if(sample(mid).x()<lo)left=mid+1;else right=mid;}if(left>=int(dataSize())||sample(left).x()>hi){painter->save();painter->setPen(Qt::darkGray);painter->drawText(rect,Qt::AlignCenter,QStringLiteral("当前窗口无统计采样点，请扩大时间范围"));painter->restore();return;}}if(kind=="snapshot"){painter->save();painter->setPen(pen());painter->setBrush(pen().color());for(int i=from;i<=to;++i){const auto p=sample(i);const QPointF pos(x.transform(p.x()),y.transform(p.y()));if(rect.adjusted(-3,-3,3,3).contains(pos))painter->drawEllipse(pos,2,2);}painter->restore();return;}
  const auto breaks=QCoreApplication::instance()->property("bladeScopeSourceBreaks").toMap().value(key).toList();int start=from;
  for(const auto& value:breaks){double t=value.toDouble()-(offsetGetter?offsetGetter():0.);if(t<=sample(from).x()||t>sample(to).x())continue;int lo=start,hi=to+1;while(lo<hi){int mid=lo+(hi-lo)/2;if(sample(mid).x()<t)lo=mid+1;else hi=mid;}part(painter,x,y,rect,start,lo-1);start=lo;}
  part(painter,x,y,rect,start,to);
 }
};
}

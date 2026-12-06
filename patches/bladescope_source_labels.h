#pragma once
#include <QtCore>
namespace BladeSourceLabels {
inline QVariantMap all(){return QCoreApplication::instance()->property("bladeScopeSourceLabels").toMap();}
inline QVariantMap info(const QString& id){return all().value(id).toMap();}
inline QString chinese(const QString& id){const auto row=info(id);const auto cn=row.value("cn").toString();if(cn.isEmpty())return {};int count=0;for(const auto& value:all()){const auto other=value.toMap();if(other.value("source")==row.value("source")&&other.value("cn").toString()==cn)++count;}return count>1?cn+QString("〔列%1〕").arg(row.value("column").toInt()+1):cn;}
inline QString raw(const QString& id){return info(id).value("raw",id).toString();}
inline QString display(const QString& id,int mode){const auto row=info(id);const auto original=row.value("raw",id).toString();QString cn=chinese(id);if(cn.isEmpty()&&row.isEmpty())cn=QCoreApplication::instance()->property("bladeScopeTagAliases").toMap().value(id).toString();return mode==1||cn.isEmpty()?original:mode==2&&cn!=original?cn+" ("+original+")":cn;}
inline bool sparse(const QString& id){auto kind=info(id).value("kind").toString();return kind=="snapshot"||kind=="action";}
inline bool unsuitableForUniformAnalysis(const QString& id){auto row=info(id);return row.value("format")=="goldwind-ofile"||row.value("mixed").toBool();}
}

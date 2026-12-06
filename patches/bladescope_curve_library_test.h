#pragma once
#include "bladescope_curve_library.h"
#include <QTemporaryDir>
inline void verifyCurveLibrary(){
 using namespace BladeFitUI;using namespace BladeCurves;
 QTemporaryDir temp;if(!temp.isValid())throw std::runtime_error("曲线库测试目录失败");
 QStringList models,units,first,second;
 for(int i=0;i<705;++i){models<<QString();units<<QString();first<<QString();second<<QString();}
 models[0]="设备型号";units[0]="风速(m/s)";first[0]="3";second[0]="4";
 for(int col:{1,3,704}){models[col]=col==704?"新厂家New-2MW":"金风TEST-6.25";units[col]="合同中给出功率[Kw]";first[col]=col==3?"999":"0";second[col]="100";}
 CurveSheet sheet{{models,units,first,second,QStringList{"补齐说明：风速相邻点插值；含估算与切出假设，需核对"}},1,0,1};
 auto write=[&](const QString& name,const CurveSheet& value){QString path=temp.filePath(name);QFile f(path);if(!f.open(QIODevice::WriteOnly)||f.write(writeCurveSheet(value))<=0)throw std::runtime_error("曲线测试文件失败");return path;};
 auto parsed=parse(write("wide.xlsx",sheet));
 if(!parsed.curves[0].toObject()["notes"].toString().contains("估算"))throw std::runtime_error("估算说明被截断");
 if(parsed.curves.size()!=2||parsed.duplicates!=1||parsed.curves[0].toObject()["points"].toArray()[0].toArray()[1].toDouble()!=0||
    parsed.curves[1].toObject()["column"].toString()!="AAC")throw std::runtime_error("多列/空列/首列去重解析失败");
 int added=0,unchanged=0;auto library=merge({},parsed.curves,added,unchanged);
 if(added!=2)throw std::runtime_error("新增曲线失败");
 library=merge(library,parsed.curves,added,unchanged);
 if(added!=0||unchanged!=2||library.size()!=2)throw std::runtime_error("重复导入未跳过");
 auto changed=parsed.curves[0].toObject();changed["points"]=QJsonArray{QJsonArray{3,1},QJsonArray{4,100}};changed["hash"]=digest(changed["points"].toArray());
 library=merge(library,QJsonArray{changed},added,unchanged);
 if(library.size()!=3||added!=1)throw std::runtime_error("更新未保留旧版本");
 CurveSheet legacy{{QStringList{"Wind(m/s)","Power (kW)"},QStringList{"3","0"},QStringList{"4","100"}},0,0,1};
 if(parse(write("legacy.xlsx",legacy)).curves.size()!=1)throw std::runtime_error("旧曲线不兼容");
 auto invalid=sheet;invalid.rows[3][1]="3";invalid.rows[3][0]="3";
 bool rejected=false;try{parse(write("invalid.xlsx",invalid));}catch(...){rejected=true;}
 if(!rejected)throw std::runtime_error("重复风速未拒绝");
}

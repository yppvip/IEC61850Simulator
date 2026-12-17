#include "TypedValue.hpp"
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cmath>
#include <limits>
namespace iec61850sim {
namespace {
QString DecimalIdentity(QString input) {
    input=input.toLower();bool negative=input.startsWith('-');if(input.startsWith('+')||negative)input.remove(0,1);
    auto parts=input.split('e');int exponent=parts.size()>1?parts[1].toInt():0;auto digits=parts[0];
    const int dot=digits.indexOf('.');if(dot>=0){exponent-=digits.size()-dot-1;digits.remove(dot,1);}
    while(digits.startsWith('0'))digits.remove(0,1);if(digits.isEmpty())return "0";
    while(digits.endsWith('0')){digits.chop(1);++exponent;}return (negative?"-":"")+digits+'e'+QString::number(exponent);
}
}
TypedValueValidation ValidateTypedValue(const TypedValueSpec& spec,const QString& text) {
    TypedValueValidation result;result.reason="read-only-or-unknown-type";
    if(!spec.writable || text.size()>2048)return result;
    const auto value=text.trimmed();result.reason="invalid-value";
    if(spec.bType=="BOOLEAN") {if(value!="true"&&value!="false")return result;result.normalized=value;}
    else if(spec.bType=="ENUM") {if(!spec.enumValues.contains(value)){result.reason="enum-item-required";return result;}result.normalized=value;}
    else if(spec.bType.startsWith("INT") || spec.bType.startsWith("UINT")) {
        const bool unsignedType=spec.bType.startsWith("UINT");const int bits=spec.bType.mid(unsignedType?4:3).toInt();
        if(bits!=8&&bits!=16&&bits!=24&&bits!=32&&bits!=64){result.reason="read-only-or-unknown-type";return result;}
        if(!QRegularExpression(unsignedType?"^[+]?[0-9]+$":"^[+-]?[0-9]+$").match(value).hasMatch())return result;
        bool ok=false;
        if(unsignedType) {
            const auto number=value.toULongLong(&ok);const auto maximum=bits==64?std::numeric_limits<quint64>::max():((quint64(1)<<bits)-1);
            if(!ok||number>maximum){result.reason="integer-out-of-range";return result;}result.normalized=QString::number(number);
        } else {
            const auto number=value.toLongLong(&ok);const auto minimum=bits==64?std::numeric_limits<qint64>::min():-(qint64(1)<<(bits-1));
            const auto maximum=bits==64?std::numeric_limits<qint64>::max():((qint64(1)<<(bits-1))-1);
            if(!ok||number<minimum||number>maximum){result.reason="integer-out-of-range";return result;}result.normalized=QString::number(number);
        }
    } else if(spec.bType=="FLOAT32"||spec.bType=="FLOAT64") {
        if(value.size()>256 || !QRegularExpression("^[+-]?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]{1,4})?$").match(value).hasMatch())return result;
        bool ok=false;const auto number=value.toDouble(&ok);
        if(!ok||!std::isfinite(number)||(number==0&&DecimalIdentity(value)!="0")){result.reason="nonfinite-or-unrepresentable";return result;}
        if(spec.bType=="FLOAT32") {
            const float actual=static_cast<float>(number);
            if(!std::isfinite(actual)||(number!=0&&actual==0)){result.reason="nonfinite-or-unrepresentable";return result;}
            result.normalized=QString::number(actual,'g',std::numeric_limits<float>::max_digits10);
        } else result.normalized=QString::number(number,'g',std::numeric_limits<double>::max_digits10);
        result.precisionChanged=DecimalIdentity(value)!=DecimalIdentity(result.normalized);
        const double actual=result.normalized.toDouble();
        result.softExceeded=(spec.softMinimum&&actual<*spec.softMinimum)||(spec.softMaximum&&actual>*spec.softMaximum);
    } else if(spec.bType=="QUALITY_DTO") {
        const auto json=QJsonDocument::fromJson(value.toUtf8());if(!json.isObject())return result;const auto object=json.object();
        if(object.size()!=4 || !QStringList{"good","questionable","invalid","reserved"}.contains(object["validity"].toString()))return result;
        for(const auto* key:{"test","operatorBlocked","oscillatory"})if(!object[key].isBool())return result;
        result.normalized=QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
    } else if(spec.bType=="TIMESTAMP_DTO") {
        if(!QRegularExpression("^\\d{4}-\\d{2}-\\d{2}T\\d{2}:\\d{2}:\\d{2}(?:\\.[0-9]{1,3})?(?:Z|[+-]\\d{2}:\\d{2})$").match(value).hasMatch())return result;
        const auto time=QDateTime::fromString(value,Qt::ISODateWithMs);if(!time.isValid())return result;
        result.normalized=time.toUTC().toString(Qt::ISODateWithMs);
    } else {result.reason="read-only-or-unknown-type";return result;}
    if((spec.bType.startsWith("INT")||spec.bType.startsWith("UINT"))&&(spec.softMinimum||spec.softMaximum)) {
        const double number=result.normalized.toDouble();result.softExceeded=(spec.softMinimum&&number<*spec.softMinimum)||(spec.softMaximum&&number>*spec.softMaximum);
    }
    result.valid=true;result.reason="valid";return result;
}
}

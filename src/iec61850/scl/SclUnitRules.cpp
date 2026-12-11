#include "SclUnitRules.hpp"
#include <QMap>
#include <QSet>

namespace Scl {
UnitValueKind ClassifyUnitValue(const QString& cdc, const QString& path,
                               const QString& fc, const QString& basicType)
{
    if (path.isEmpty()) return UnitValueKind::Object;
    if (path == "units" || path.startsWith("units.")) return UnitValueKind::Configuration;
    const auto parts = path.split('.');
    if (parts.front() == "q" || parts.front() == "t") return UnitValueKind::NotApplicable;
    const bool numeric = (parts.back() == "f" && basicType == "FLOAT32")
        || (parts.back() == "i" && basicType == "INT32");
    if (!numeric) return UnitValueKind::Unsupported;
    if (fc == "MX" && (cdc == "MV" || cdc == "SAV") && parts.size() == 2
        && (parts.front() == "instMag" || (cdc == "MV" && (parts.front() == "mag" || parts.front() == "subMag"))))
        return UnitValueKind::Magnitude;
    if (fc == "MX" && cdc == "CMV" && parts.size() == 3
        && (parts.front() == "cVal" || parts.front() == "instCVal" || parts.front() == "subCVal")) {
        if (parts[1] == "mag") return UnitValueKind::Magnitude;
        if (parts[1] == "ang") return UnitValueKind::Angle;
    }
    if (cdc == "ASG" && (fc == "SP" || fc == "SG" || fc == "SE") && parts.size() == 2 && parts.front() == "setMag")
        return UnitValueKind::Setting;
    return UnitValueKind::Unsupported;
}

std::optional<int> UnitMultiplierExponent(const QString& literal, int ordinal)
{
    static const QMap<int,QString> prefixes{{-24,"y"},{-21,"z"},{-18,"a"},{-15,"f"},{-12,"p"},
        {-9,"n"},{-6,QString::fromUtf8("µ")},{-3,"m"},{-2,"c"},{-1,"d"},{0,""},{1,"da"},{2,"h"},
        {3,"k"},{6,"M"},{9,"G"},{12,"T"},{15,"P"},{18,"E"},{21,"Z"},{24,"Y"}};
    const auto it = prefixes.constFind(ordinal);
    if (it != prefixes.cend() && *it == literal) return ordinal;
    return {};
}

QString UnitFormula(const QString& literal, int exponent)
{
    return QStringLiteral("10^%1 × (%2)").arg(exponent).arg(literal.isEmpty() ? QStringLiteral("1") : literal);
}

QString UnitMultiplierFactor(int exponent)
{
    if (exponent < -24 || exponent > 24) return {};
    return exponent >= 0 ? QStringLiteral("1") + QString(exponent,'0')
        : QStringLiteral("0.") + QString(-exponent-1,'0') + '1';
}

bool IsSupportedUnitLiteral(const QString& literal)
{
    static const QSet<QString> units{"","m","s","A","V","W","VA","VAr","Hz","ohm","F","H","S","J","Pa",
        "kg","deg","rad",QString::fromUtf8("°C"),"dB","dBm",QString::fromUtf8("m²"),QString::fromUtf8("m³"),"m/s","V/Hz","Wh","VAh","VArh"};
    return units.contains(literal);
}

QString ComposeUnit(const QString& literal, int exponent)
{
    if (exponent == 0) return literal.isEmpty() ? QStringLiteral("1（无量纲）") : literal;
    static const QSet<QString> simple{"m","s","A","V","W","VA","VAr","Hz","ohm","F","H","S","J","Pa"};
    static const QMap<int,QString> prefixes{{-9,"n"},{-6,QString::fromUtf8("µ")},{-3,"m"},{3,"k"},{6,"M"},{9,"G"}};
    const auto prefix = prefixes.constFind(exponent);
    if (simple.contains(literal) && prefix != prefixes.cend()) return *prefix + literal;
    return UnitFormula(literal,exponent);
}
}

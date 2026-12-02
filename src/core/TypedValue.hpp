#pragma once
#include <QString>
#include <QStringList>
#include <optional>
namespace iec61850sim {
struct TypedValueSpec {
    QString bType="UNKNOWN";
    QStringList enumValues;
    bool writable=false;
    std::optional<double> softMinimum,softMaximum;
};
struct TypedValueValidation {
    bool valid=false,precisionChanged=false,softExceeded=false;
    QString normalized,reason;
};
// Locale-independent values; no connection, unit conversion or GUI side effects.
TypedValueValidation ValidateTypedValue(const TypedValueSpec&,const QString&);
}

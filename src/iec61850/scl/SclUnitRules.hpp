#pragma once

#include <QString>
#include <optional>

namespace Scl {
enum class UnitProfile { Unconfirmed, Explicit2007B4 };
enum class UnitValueKind { Object, Magnitude, Angle, Setting, Configuration, NotApplicable, Unsupported };

// unit-0.1 is an intentionally bounded model subset, not a CDC validator.
UnitValueKind ClassifyUnitValue(const QString& cdc, const QString& path,
                               const QString& fc, const QString& basicType);
std::optional<int> UnitMultiplierExponent(const QString& literal, int ordinal);
QString UnitMultiplierFactor(int exponent);
bool IsSupportedUnitLiteral(const QString& literal);
QString ComposeUnit(const QString& literal, int exponent);
QString UnitFormula(const QString& literal, int exponent);
}

#pragma once
#include <QColor>
#include <QPalette>

namespace iec61850sim {
struct ThemeTokens
{
    QColor base,panel,raised,sunken,border,strong,text,secondary,muted,accent;
    QColor live,simulation,file,derived,warning,error,offline;
    static ThemeTokens For(bool dark);
    static ThemeTokens Current();
    QPalette Palette() const;
    static QColor ReadableInk(QColor foreground, const QColor& background);
    static constexpr int SingleLineMinimum=26;
    static constexpr int ControlMinimum=28;
};
}

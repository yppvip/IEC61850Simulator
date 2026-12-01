#include "ThemeTokens.hpp"
#include <QApplication>
#include <QVariant>
#include <cmath>

namespace iec61850sim {
namespace {
double Luminance(const QColor& color)
{
    const auto channel=[](double c){return c<=0.04045 ? c/12.92 : std::pow((c+0.055)/1.055,2.4);};
    return 0.2126*channel(color.redF())+0.7152*channel(color.greenF())+0.0722*channel(color.blueF());
}
QColor Blend(const QColor& a,const QColor& b,double amount)
{
    return QColor::fromRgbF(a.redF()*(1-amount)+b.redF()*amount,
        a.greenF()*(1-amount)+b.greenF()*amount,a.blueF()*(1-amount)+b.blueF()*amount);
}
}
ThemeTokens ThemeTokens::For(bool dark)
{
    if(dark) return {QColor("#0B1219"),QColor("#131C26"),QColor("#1A2530"),QColor("#0E1620"),
        QColor("#26333F"),QColor("#35485A"),QColor("#E6EDF2"),QColor("#9FB0BF"),QColor("#6E8091"),QColor("#35C2E8"),
        QColor("#3FD9A4"),QColor("#FFB74A"),QColor("#7AA2FF"),QColor("#9FB0BF"),QColor("#F2C744"),QColor("#FF6B6B"),QColor("#6E8091")};
    return {QColor("#F2F5F7"),QColor("#FFFFFF"),QColor("#FFFFFF"),QColor("#E9EEF2"),
        QColor("#D9E1E7"),QColor("#B9C6D0"),QColor("#15202A"),QColor("#4C5C69"),QColor("#788894"),QColor("#0E85A8"),
        QColor("#0F8A61"),QColor("#A96200"),QColor("#2E5FD0"),QColor("#4C5C69"),QColor("#84650A"),QColor("#C23A31"),QColor("#8996A1")};
}
ThemeTokens ThemeTokens::Current() { return For(!qApp || qApp->property("UiTheme").toString()!="light"); }
QColor ThemeTokens::ReadableInk(QColor foreground,const QColor& background)
{
    // Keep design hues; adjust text only where the reference accent misses AA.
    for(int i=0;i<24;++i) {
        const double a=Luminance(foreground),b=Luminance(background);
        if((qMax(a,b)+0.05)/(qMin(a,b)+0.05)>=4.5) break;
        foreground=Luminance(background)>0.4 ? foreground.darker(108) : foreground.lighter(108);
    }
    return foreground;
}
QPalette ThemeTokens::Palette() const
{
    QPalette p;
    p.setColor(QPalette::Window,base); p.setColor(QPalette::WindowText,text);
    p.setColor(QPalette::Base,sunken); p.setColor(QPalette::AlternateBase,panel);
    p.setColor(QPalette::Text,text); p.setColor(QPalette::Button,raised); p.setColor(QPalette::ButtonText,text);
    p.setColor(QPalette::ToolTipBase,raised); p.setColor(QPalette::ToolTipText,text);
    p.setColor(QPalette::Highlight,Blend(sunken,accent,0.12)); p.setColor(QPalette::HighlightedText,text);
    p.setColor(QPalette::Link,ReadableInk(accent,panel)); p.setColor(QPalette::LinkVisited,p.color(QPalette::Link));
    p.setColor(QPalette::PlaceholderText,ReadableInk(secondary,sunken));
    for(auto role : {QPalette::Text,QPalette::WindowText,QPalette::ButtonText}) p.setColor(QPalette::Disabled,role,muted);
    return p;
}
}

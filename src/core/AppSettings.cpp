#include "AppSettings.hpp"
#include <QSettings>

namespace iec61850sim {
namespace {
QSettings Store() { return QSettings(QSettings::defaultFormat(), QSettings::UserScope,
    "IEC61850Simulator", "IEC61850Simulator"); }
}
AppSettings::AppSettings(QObject* parent) : QObject(parent)
{
    auto store=Store();
    m_theme=store.value("Ui/Theme","dark").toString();
    m_language=store.value("Ui/Language","zh").toString();
    if(m_theme!="light") m_theme="dark";
    if(m_language!="en") m_language="zh";
}
bool AppSettings::Save(const QString& key,const QString& value)
{
    auto store=Store(); store.setValue(key,value); store.sync();
    return store.status()==QSettings::NoError;
}
bool AppSettings::SetTheme(const QString& value)
{
    if(value!="dark" && value!="light") return false;
    if(value==m_theme) return true;
    if(!Save("Ui/Theme",value)) return false;
    m_theme=value; emit ThemeChanged(value); return true;
}
bool AppSettings::SetLanguage(const QString& value)
{
    if(value!="zh" && value!="en") return false;
    if(value==m_language) return true;
    if(!Save("Ui/Language",value)) return false;
    m_language=value; emit LanguageChanged(value); return true;
}
}

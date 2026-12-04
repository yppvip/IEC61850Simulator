#include "AppSettings.hpp"
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QReadWriteLock>
#include <QDir>
#include <QCoreApplication>
#include <QLocale>
#include <QTimeZone>
#include <QRegularExpression>

namespace iec61850sim {
namespace {
QReadWriteLock OptionsLock;
QVariantMap CurrentOptions;
void Publish(const QVariantMap& values){QWriteLocker lock(&OptionsLock);CurrentOptions=values;}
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
    m_options=Defaults();
    const auto saved=QJsonDocument::fromJson(store.value("Ui/Options").toByteArray()).object().toVariantMap();
    for(auto it=saved.cbegin();it!=saved.cend();++it)if(Validate(it.key(),it.value()))m_options[it.key()]=it.value();
    Publish(m_options);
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
QVariantMap AppSettings::Defaults(){static const QVariantMap defaults={
    {"appearance.fontPixels",13},{"appearance.density","comfortable"},
    {"time.mode","offset"},{"time.offsetMinutes",480},
    {"network.timeoutMs",3000},{"network.reconnect",true},{"network.adapter",QString()},
    {"simulation.quality","good"},{"simulation.valueSource","manual"},{"simulation.allowRequests",false},
    {"storage.sceneDirectory",QDir::homePath()},{"storage.exportDirectory",QDir::homePath()},
    {"logs.maxRows",5000},{"logs.level","all"}
};return defaults;}
bool AppSettings::Validate(const QString& key,const QVariant& value){
    const auto defaults=Defaults();if(!defaults.contains(key))return false;
    if(defaults[key].metaType().id()==QMetaType::Int){bool ok=false;const auto number=value.toDouble(&ok);if(!ok||value.metaType().id()==QMetaType::Bool||number!=value.toInt())return false;}
    if(defaults[key].metaType().id()==QMetaType::QString&&value.metaType().id()!=QMetaType::QString)return false;
    if(key=="appearance.fontPixels")return value.toInt()>=12&&value.toInt()<=20;
    if(key=="appearance.density")return QStringList{"compact","comfortable"}.contains(value.toString());
    if(key=="time.mode")return QStringList{"utc","system","offset"}.contains(value.toString());
    if(key=="time.offsetMinutes")return value.toInt()>=-840&&value.toInt()<=840;
    if(key=="network.timeoutMs")return value.toInt()>=100&&value.toInt()<=60000;
    if(key=="network.reconnect"||key=="simulation.allowRequests")return value.metaType().id()==QMetaType::Bool;
    if(key=="network.adapter")return value.toString().size()<=256;
    if(key=="simulation.quality")return QStringList{"good","questionable","invalid"}.contains(value.toString());
    if(key=="simulation.valueSource")return QStringList{"manual","scan"}.contains(value.toString());
    if(key.startsWith("storage."))return !value.toString().trimmed().isEmpty()&&value.toString().size()<=1024;
    if(key=="logs.maxRows")return value.toInt()>=100&&value.toInt()<=5000;
    if(key=="logs.level")return QStringList{"all","INFO","WARN","ERROR"}.contains(value.toString());
    return false;
}
QVariant AppSettings::Option(const QString& key) const{return m_options.value(key);}
bool AppSettings::ApplyGroup(const QString& group,const QVariantMap& values,QString* error){
    auto next=m_options;
    for(auto it=values.cbegin();it!=values.cend();++it){if(!it.key().startsWith(group+'.')||!Validate(it.key(),it.value())){if(error)*error="invalid-preference: "+it.key();return false;}next[it.key()]=it.value();}
    if(next==m_options)return true;
    auto store=Store();store.setValue("Ui/Options",QJsonDocument::fromVariant(next).toJson(QJsonDocument::Compact));store.sync();
    if(store.status()!=QSettings::NoError){if(error)*error="preferences-save-failed";return false;}
    m_options=next;Publish(next);emit OptionsChanged();return true;
}
QVariant UiOption(const QString& key){QReadLocker lock(&OptionsLock);return CurrentOptions.value(key,AppSettings::Defaults().value(key));}
QString DisplayTimeZone(){const auto mode=UiOption("time.mode").toString();if(mode=="utc")return "UTC";if(mode=="system")return "system";const int minutes=UiOption("time.offsetMinutes").toInt();return QString("UTC%1%2:%3").arg(minutes<0?"-":"+").arg(qAbs(minutes)/60,2,10,QChar('0')).arg(qAbs(minutes)%60,2,10,QChar('0'));}
QString DisplayDateTime(const QDateTime& utc){if(!utc.isValid())return {};const auto mode=UiOption("time.mode").toString();return (mode=="utc"?utc.toUTC():mode=="system"?utc.toLocalTime():utc.toOffsetFromUtc(UiOption("time.offsetMinutes").toInt()*60)).toString(Qt::ISODateWithMs);}
QString DisplayOffsetMetadata(){const auto mode=UiOption("time.mode").toString();if(mode=="system")return "system:"+QString::fromUtf8(QTimeZone::systemTimeZoneId());const auto zone=DisplayTimeZone();return zone.startsWith("UTC+")||zone.startsWith("UTC-")?zone.mid(3):zone;}
QString DisplayLocale(){const auto language=QCoreApplication::instance()?QCoreApplication::instance()->property("UiLanguage").toString():QString();return language.isEmpty()?QLocale().name():language;}
QString UiTimeCaption(QString text){if(text.size()<256&&!text.contains("默认")&&!text.contains("default",Qt::CaseInsensitive)){static const QRegularExpression offset("(?:UTC)?\\+08:00");text.replace(offset,DisplayTimeZone());}return text;}
}

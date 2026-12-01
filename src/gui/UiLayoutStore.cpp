#include "UiLayoutStore.hpp"
#include <DockManager.h>
#include <QCryptographicHash>
#include <QDateTime>
#include <QSettings>
#include <QStringList>
namespace iec61850sim {
namespace {
QSettings Settings() { return QSettings(QSettings::defaultFormat(),QSettings::UserScope,"IEC61850Simulator","IEC61850Simulator"); }
QByteArray Digest(const QByteArray& bytes) { return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256); }
}
void UiLayoutStore::Backup(const QString& prefix,const QString& reason)
{
    auto settings=Settings();
    settings.beginGroup(prefix); const auto keys=settings.allKeys();
    QByteArray identity;
    for(const auto& key:keys) identity+=key.toUtf8()+settings.value(key).toByteArray();
    const auto backup="UiLayoutBackups/"+prefix+'/'+QString::fromLatin1(Digest(identity).toHex());
    settings.endGroup();
    if(!settings.contains(backup+"/Reason")) {
        for(const auto& key:keys) settings.setValue(backup+"/Original/"+key,settings.value(prefix+'/'+key));
        settings.setValue(backup+"/Reason",reason);
        settings.setValue(backup+"/SavedAtUtc",QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        settings.sync();
    }
}
bool UiLayoutStore::Restore(ads::CDockManager* manager,const QString& prefix,int version,
    const QString& stateKey,const QString& versionKey,const QString& digestKey)
{
    auto settings=Settings();
    manager->setProperty("InspectorPinned",settings.value(prefix+"/InspectorPinned",false));
    manager->setProperty("NavigationPinned",settings.value(prefix+"/NavigationPinned",false));
    manager->setProperty("LayoutWasRestored",false);
    const auto state=settings.value(prefix+'/'+stateKey).toByteArray();
    if(state.isEmpty() && !settings.contains(prefix+'/'+versionKey)) return true;
    bool number=false;
    const int stored=settings.value(prefix+'/'+versionKey).toInt(&number);
    QString reason;
    if(!number || stored!=version) reason=QStringLiteral("布局版本不兼容");
    else if(state.isEmpty() || settings.value(prefix+'/'+digestKey).toByteArray()!=Digest(state)) reason=QStringLiteral("布局摘要不匹配");
    else if(!manager->restoreState(state,version)) reason=QStringLiteral("ADS 布局数据损坏");
    if(reason.isEmpty()) {manager->setProperty("LayoutWasRestored",true); return true;}
    Backup(prefix,reason); manager->setProperty("LayoutFallback",reason); return false;
}
void UiLayoutStore::Save(ads::CDockManager* manager,const QString& prefix,int version,
    const QString& stateKey,const QString& versionKey,const QString& digestKey)
{
    auto settings=Settings(); const auto state=manager->saveState(version);
    settings.setValue(prefix+'/'+stateKey,state); settings.setValue(prefix+'/'+versionKey,version);
    settings.setValue(prefix+'/'+digestKey,Digest(state));
    settings.setValue(prefix+"/InspectorPinned",manager->property("InspectorPinned"));
    settings.setValue(prefix+"/NavigationPinned",manager->property("NavigationPinned")); settings.sync();
    if(settings.status()!=QSettings::NoError) qWarning("Cannot save UI layout: %s",qPrintable(prefix));
}
}

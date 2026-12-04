#include "UiCommandRegistry.hpp"
#include <QAction>
#include <QShortcut>
#include <QSettings>
#include <QWidget>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
namespace iec61850sim {
namespace {QSettings Store(){return QSettings(QSettings::defaultFormat(),QSettings::UserScope,"IEC61850Simulator","IEC61850Simulator");}}
UiCommandRegistry::UiCommandRegistry(QObject* parent):QObject(parent){setObjectName("UiCommands");}
QString UiCommandRegistry::Shortcut(const UiCommand& c) const{return (c.action?c.action->shortcut():c.shortcut?c.shortcut->key():QKeySequence()).toString(QKeySequence::PortableText);}
void UiCommandRegistry::Restore(UiCommand& c){const auto data=QJsonDocument::fromJson(Store().value("Ui/Shortcuts").toByteArray()).object();if(!data.contains(c.id))return;const auto saved=data[c.id].toString();if(!Conflict(c.id,saved).isEmpty())return;const QKeySequence key(saved,QKeySequence::PortableText);if(c.action)c.action->setShortcut(key);if(c.shortcut)c.shortcut->setKey(key);}
void UiCommandRegistry::Register(const QString& id,QAction* action,const QString& title){for(const auto& c:m_commands)if(c.id==id)return;UiCommand c;c.id=id;c.title=title.isEmpty()?action->text():title;c.action=action;c.defaults=action->shortcut();m_commands.append(c);Restore(m_commands.last());}
void UiCommandRegistry::Register(const QString& id,QShortcut* shortcut,const QString& title){for(const auto& c:m_commands)if(c.id==id)return;UiCommand c;c.id=id;c.title=title;c.shortcut=shortcut;c.defaults=shortcut->key();m_commands.append(c);Restore(m_commands.last());}
QString UiCommandRegistry::Conflict(const QString& id,const QString& portable) const{
    const QKeySequence key(portable,QKeySequence::PortableText);
    if(!portable.isEmpty()&&(key.isEmpty()||key.count()>2||key.toString(QKeySequence::PortableText).contains("Unknown")))return "invalid-shortcut";
    const QStringList reserved{"Ctrl+C","Ctrl+Shift+C","Ctrl+V","Ctrl+X","Ctrl+A","Ctrl+Z","Ctrl+Y","Ctrl+Shift+Z","Return","Enter","Escape","Space","Tab","Backspace","Delete"};
    if(!key.isEmpty()&&reserved.contains(QKeySequence(key[0]).toString(QKeySequence::PortableText)))return "editor-or-view-owned";
    if(!key.isEmpty()&&QKeySequence(key[0])==QKeySequence("F1")&&(id!="help"||key.count()!=1))return "F1-help-only";
    if(id=="help"&&key!=QKeySequence("F1"))return "F1-help-required";
    if(!key.isEmpty()){const auto first=key[0];const auto code=first.key();if(first.keyboardModifiers()==Qt::NoModifier&&(code<Qt::Key_F1||code>Qt::Key_F35))return "unmodified-key-owned-by-view";}
    for(const auto& c:m_commands)if(c.id!=id&&!key.isEmpty()){const QKeySequence other(Shortcut(c),QKeySequence::PortableText);if(!other.isEmpty()&&(key.matches(other)!=QKeySequence::NoMatch||other.matches(key)!=QKeySequence::NoMatch))return "conflict: "+c.id;}
    return {};
}
bool UiCommandRegistry::Rebind(const QString& id,const QString& portable,QString* error){const auto conflict=Conflict(id,portable);if(!conflict.isEmpty()){if(error)*error=conflict;return false;}for(auto& c:m_commands)if(c.id==id&&c.editable){auto store=Store();auto data=QJsonDocument::fromJson(store.value("Ui/Shortcuts").toByteArray()).object();data[id]=portable;store.setValue("Ui/Shortcuts",QJsonDocument(data).toJson(QJsonDocument::Compact));store.sync();if(store.status()!=QSettings::NoError)return false;const QKeySequence key(portable,QKeySequence::PortableText);if(c.action)c.action->setShortcut(key);if(c.shortcut)c.shortcut->setKey(key);emit Changed();return true;}return false;}
bool UiCommandRegistry::Reset(QString* error){Q_UNUSED(error);auto store=Store();store.remove("Ui/Shortcuts");store.sync();if(store.status()!=QSettings::NoError)return false;for(auto& c:m_commands){if(c.action)c.action->setShortcut(c.defaults);if(c.shortcut)c.shortcut->setKey(c.defaults);}emit Changed();return true;}
bool UiCommandRegistry::Enabled(const UiCommand& c) const{if(c.action)return c.action->isEnabled();if(c.shortcut){auto* widget=qobject_cast<QWidget*>(c.shortcut->parent());return c.shortcut->isEnabled()&&widget&&widget->isVisible();}return false;}
QStringList UiCommandRegistry::Recent() const{return Store().value("Ui/RecentCommands").toStringList();}
bool UiCommandRegistry::Execute(const QString& id){for(const auto& c:m_commands)if(c.id==id&&Enabled(c)){if(c.action)c.action->trigger();else emit c.shortcut->activated();auto recent=Recent();recent.removeAll(id);recent.prepend(id);while(recent.size()>10)recent.removeLast();auto store=Store();store.setValue("Ui/RecentCommands",recent);emit Changed();return true;}return false;}
void UiCommandRegistry::FinishRegistration(){for(const auto& c:m_commands)if(!Conflict(c.id,Shortcut(c)).isEmpty()){auto store=Store();store.setValue("Ui/ShortcutBackups/"+QString::number(QDateTime::currentMSecsSinceEpoch()),store.value("Ui/Shortcuts"));Reset();setProperty("ValidationMessage","Saved shortcut conflicts were backed up and defaults restored.");break;}}
}

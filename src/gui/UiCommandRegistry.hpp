#pragma once
#include <QObject>
#include <QPointer>
#include <QKeySequence>
#include <QVector>
class QAction;
class QShortcut;
namespace iec61850sim {
struct UiCommand {
    QString id,title,reason;QKeySequence defaults;
    QPointer<QAction> action;QPointer<QShortcut> shortcut;
    bool editable=true;
};
class UiCommandRegistry final:public QObject {
    Q_OBJECT
public:
    explicit UiCommandRegistry(QObject* parent);
    void Register(const QString& id,QAction*,const QString& title={});
    void Register(const QString& id,QShortcut*,const QString& title);
    const QVector<UiCommand>& Commands() const{return m_commands;}
    QString Shortcut(const UiCommand&) const;
    QString Conflict(const QString& id,const QString& portable) const;
    bool Rebind(const QString& id,const QString& portable,QString* error=nullptr);
    bool Reset(QString* error=nullptr);
    bool Execute(const QString& id);
    bool Enabled(const UiCommand&) const;
    QStringList Recent() const;
    void FinishRegistration();
signals:
    void Changed();
private:
    void Restore(UiCommand&);
    QVector<UiCommand> m_commands;
};
}

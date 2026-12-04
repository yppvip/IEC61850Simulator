#pragma once
#include <QObject>
#include <QVector>
#include <QPointer>
#include <QDateTime>
#include <functional>
namespace iec61850sim {
struct UiTaskRecord {QString id,source,state;QDateTime startedUtc,finishedUtc;qint64 elapsedMs=0;int progress=-1;bool active=false;QPointer<QObject> owner;std::function<void()> cancel;};
class UiTaskJournal final:public QObject {
    Q_OBJECT
public:
    explicit UiTaskJournal(QObject* parent=nullptr);
    const QVector<UiTaskRecord>& Records() const{return m_records;}
    void Update(QObject*,const QString& source,const QString& state,std::function<void()> cancel={},int progress=-1);
    bool Cancel(const QString& id);
signals:
    void Changed();
private:QVector<UiTaskRecord> m_records;
};
void ReportUiTask(QObject*,const QString& source,const QString& state,std::function<void()> cancel={},int progress=-1);
}

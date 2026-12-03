#pragma once
#include "ConnectionProfile.hpp"
#include <QObject>
#include <QVector>
namespace iec61850sim {
// Shared configuration only. Sessions take independent copies.
class ConnectionProfileStore final:public QObject {
    Q_OBJECT
public:
    explicit ConnectionProfileStore(QObject* parent=nullptr);
    const QVector<ConnectionProfile>& Profiles() const {return m_profiles;}
    QUuid Add(ConnectionProfile profile);
private:
    QVector<ConnectionProfile> m_profiles;
signals:
    void Changed();
};
}

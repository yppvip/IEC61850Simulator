#include "AppSettings.hpp"
#include "ConnectionProfileStore.hpp"
namespace iec61850sim {
ConnectionProfileStore::ConnectionProfileStore(QObject* parent):QObject(parent) {
    setObjectName("ConnectionProfileStore");ConnectionProfile a;a.name="DEMO_PROFILE_A";a.host="192.0.2.10";a.timeoutMs=UiOption("network.timeoutMs").toInt();m_profiles.append(a);
    ConnectionProfile b;b.name="DEMO_PROFILE_B";b.host="demo.example.invalid";b.timeoutMs=UiOption("network.timeoutMs").toInt();m_profiles.append(b);
}
QUuid ConnectionProfileStore::Add(ConnectionProfile profile) {
    if(m_profiles.size()>=16||profile.name.trimmed().isEmpty()||profile.name.size()>128||profile.host.trimmed().isEmpty()||profile.host.size()>253||profile.port<1||profile.port>65535||profile.timeoutMs<100||profile.timeoutMs>60000)return {};
    profile.id=QUuid::createUuid();profile.name=profile.name.trimmed();profile.host=profile.host.trimmed();m_profiles.append(profile);emit Changed();return profile.id;
}
}

#pragma once
#include <QString>
#include "AppSettings.hpp"
#include <QUuid>
namespace iec61850sim {
// Configuration only: a profile never owns a connection or session state.
struct ConnectionProfile {
    QUuid id=QUuid::createUuid();
    QString name;
    QString host;
    int port=102;
    int timeoutMs=UiOption("network.timeoutMs").toInt();
};
}

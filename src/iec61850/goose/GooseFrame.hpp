#pragma once

#include "iedsim/IedSimModel.hpp"

namespace iec61850sim::iedsim {

struct GoosePlan {
    QString key, reference, dataSet, goId, error;
    QByteArray destination;
    quint16 appId = 0;
    int vlan = -1, priority = -1;
    quint32 confRev = 0;
    int minMs = 0, maxMs = 0;
    QVector<SlotId> memberSlots;
    QStringList members;
};

struct GooseFrame {
    quint32 stNum = 1, sqNum = 0, ttl = 0;
    QDateTime changedUtc;
    QByteArray data;
    bool test = false, simulation = false;
};

QByteArray EncodeGooseData(const Value&);
QByteArray EncodeGooseFrame(const GoosePlan&, const GooseFrame&);

} // namespace iec61850sim::iedsim

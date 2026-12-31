#pragma once

#include <QByteArray>
#include <QVector>

namespace iec61850sim::iedsim {

struct SvCode {
    qint32 value = 0;
    quint32 quality = 0;
};

struct SvLayout {
    QByteArray destination, svId;
    quint16 appId = 0;
    int vlan = -1, priority = -1;
    quint32 confRev = 0;
    int channels = 0;
};

// One immutable header per stream. Only smpCnt and the ordered data words change.
class SvFrame final {
public:
    bool Prepare(const SvLayout&);
    bool Encode(quint16 smpCnt, const QVector<SvCode>&);
    const QByteArray& bytes() const { return m_bytes; }

private:
    QByteArray m_bytes;
    int m_countOffset = 0, m_dataOffset = 0, m_channels = 0;
};

} // namespace iec61850sim::iedsim

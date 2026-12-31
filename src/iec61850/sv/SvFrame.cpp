#include "SvFrame.hpp"

#include <QtEndian>
#include <algorithm>

namespace iec61850sim::iedsim {
namespace {
template<class T>
QByteArray Network(T value)
{
    QByteArray result(sizeof(T), 0);
    qToBigEndian(value, result.data());
    return result;
}

QByteArray Tlv(char tag, const QByteArray& value)
{
    QByteArray result(1, tag);
    if (value.size() < 128) result += char(value.size());
    else if (value.size() <= 255) { result += char(0x81); result += char(value.size()); }
    else { result += char(0x82); result += Network(quint16(value.size())); }
    return result + value;
}
}

bool SvFrame::Prepare(const SvLayout& p)
{
    m_bytes.clear();
    if (p.channels < 1 || p.channels > 16 || p.destination.size() != 6 ||
        !p.destination.startsWith(QByteArray::fromHex("010ccd04")) ||
        p.appId < 0x4000 || p.appId > 0x7fff || p.svId.isEmpty() || p.svId.size() > 64 ||
        !std::all_of(p.svId.begin(), p.svId.end(), [](char c) { return c >= 32 && c <= 126; }) ||
        !p.confRev || p.vlan < -1 || p.vlan > 4094 || p.priority < -1 || p.priority > 7 ||
        ((p.vlan < 0) != (p.priority < 0))) return false;
    QByteArray asdu = Tlv(0x80, p.svId);
    asdu += Tlv(0x82, QByteArray(2, 0));
    const int countOffset = asdu.size() - 2;
    asdu += Tlv(0x83, Network(p.confRev));
    asdu += Tlv(0x85, QByteArray(1, 0)); // free-running, unsynchronized
    asdu += Tlv(0x87, QByteArray(8 * p.channels, 0));
    const auto pdu = Tlv(0x60, Tlv(0x80, QByteArray(1, 1)) + Tlv(0xa2, Tlv(0x30, asdu)));
    if (pdu.size() + 8 > 1500) return false;
    m_bytes = p.destination + QByteArray::fromHex("020000000001");
    if (p.vlan >= 0) m_bytes += Network(quint16(0x8100)) + Network(quint16((p.priority << 13) | p.vlan));
    m_bytes += Network(quint16(0x88ba)) + Network(p.appId) + Network(quint16(pdu.size() + 8));
    m_bytes += QByteArray(4, 0) + pdu;
    m_channels = p.channels;
    m_countOffset = m_bytes.size() - asdu.size() + countOffset;
    m_dataOffset = m_bytes.size() - 8 * p.channels;
    return true;
}

bool SvFrame::Encode(quint16 smpCnt, const QVector<SvCode>& values)
{
    if (m_bytes.isEmpty() || values.size() != m_channels || smpCnt >= 4000) return false;
    for (const auto& v : values) if (v.quality > 0x1fff || (v.quality & 3) == 2) return false;
    auto* data = m_bytes.data();
    qToBigEndian(smpCnt, data + m_countOffset);
    for (int i = 0; i < m_channels; ++i) {
        qToBigEndian(values[i].value, data + m_dataOffset + i * 8);
        qToBigEndian(values[i].quality, data + m_dataOffset + i * 8 + 4);
    }
    return true;
}

} // namespace iec61850sim::iedsim

#include "GooseFrame.hpp"

#include <QtEndian>
#include <cmath>
#include <cstring>

namespace iec61850sim::iedsim {
namespace {
template<typename T>
QByteArray Network(T value)
{
    const auto bytes = qToBigEndian(value);
    return QByteArray(reinterpret_cast<const char*>(&bytes), sizeof(bytes));
}

QByteArray Integer(quint64 value, bool negative = false)
{
    auto bytes = Network(value);
    while (bytes.size() > 1 && bytes[0] == (negative ? char(0xff) : char(0)) &&
           bool(bytes[1] & 0x80) == negative)
        bytes.remove(0, 1);
    if (!negative && (bytes[0] & 0x80)) bytes.prepend(char(0));
    return bytes;
}

QByteArray Tlv(char tag, const QByteArray& body)
{
    QByteArray result(1, tag);
    if (body.size() < 128) result += char(body.size());
    else if (body.size() <= 255) { result += char(0x81); result += char(body.size()); }
    else { result += char(0x82); result += Network(quint16(body.size())); }
    return result + body;
}

QByteArray Utc(const QDateTime& time)
{
    const auto ms = time.toMSecsSinceEpoch();
    if (!time.isValid() || ms < 0 || ms / 1000 > UINT32_MAX) return {};
    const auto fraction = quint32((ms % 1000) * 16777216 / 1000);
    return Network(quint32(ms / 1000)) + Network((fraction << 8) | 0x3fu);
}
}

QByteArray EncodeGooseData(const Value& value)
{
    if (const auto* v = std::get_if<bool>(&value)) return Tlv(0x83, QByteArray(1, *v ? char(0xff) : 0));
    if (const auto* v = std::get_if<qint64>(&value)) return Tlv(0x85, Integer(quint64(*v), *v < 0));
    if (const auto* v = std::get_if<quint64>(&value)) return Tlv(0x86, Integer(*v));
    if (const auto* v = std::get_if<float>(&value)) {
        if (!std::isfinite(*v)) return {};
        quint32 bits;
        std::memcpy(&bits, v, sizeof(bits));
        return Tlv(0x87, QByteArray(1, 8) + Network(bits));
    }
    if (const auto* v = std::get_if<Quality>(&value)) {
        if (v->bits > 0x1fff) return {};
        QByteArray bits(3, 0);
        bits[0] = 3;
        for (int i = 0; i < 13; ++i)
            if (v->bits & (1 << i)) bits[1 + i / 8] |= char(0x80 >> (i % 8));
        return Tlv(0x84, bits);
    }
    if (const auto* v = std::get_if<QDateTime>(&value)) {
        const auto time = Utc(*v);
        if (!time.isEmpty()) return Tlv(0x91, time);
    }
    return {};
}

QByteArray EncodeGooseFrame(const GoosePlan& plan, const GooseFrame& frame)
{
    const auto time = Utc(frame.changedUtc);
    if (time.isEmpty() || frame.data.isEmpty() || plan.destination.size() != 6 ||
        !plan.error.isEmpty() || !frame.stNum || !frame.ttl) return {};
    QByteArray pdu;
    pdu += Tlv(0x80, plan.reference.toLatin1());
    pdu += Tlv(0x81, Integer(frame.ttl));
    pdu += Tlv(0x82, plan.dataSet.toLatin1());
    pdu += Tlv(0x83, plan.goId.toLatin1());
    pdu += Tlv(0x84, time);
    pdu += Tlv(0x85, Integer(frame.stNum));
    pdu += Tlv(0x86, Integer(frame.sqNum));
    pdu += Tlv(0x87, QByteArray(1, frame.test ? char(0xff) : 0));
    pdu += Tlv(0x88, Integer(plan.confRev));
    pdu += Tlv(0x89, QByteArray(1, 0));
    pdu += Tlv(0x8a, Integer(plan.memberSlots.size()));
    pdu += Tlv(0xab, frame.data);
    pdu = Tlv(0x61, pdu);
    if (pdu.size() + 8 > 1500) return {};
    QByteArray result = plan.destination + QByteArray::fromHex("020000000001");
    if (plan.vlan >= 0) result += Network(quint16(0x8100)) + Network(quint16((plan.priority << 13) | plan.vlan));
    result += Network(quint16(0x88b8)) + Network(plan.appId) + Network(quint16(pdu.size() + 8));
    result += Network(quint16(frame.simulation ? 0x8000 : 0)) + Network(quint16(0));
    return result + pdu;
}

} // namespace iec61850sim::iedsim

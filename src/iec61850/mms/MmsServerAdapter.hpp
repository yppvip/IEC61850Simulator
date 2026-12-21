#pragma once

#include "iedsim/IedSimMmsService.hpp"

namespace iec61850sim::iedsim {

class MmsServerAdapter {
public:
    MmsServerAdapter(Runtime&, MmsServiceStatus&, std::function<CommitClock()>);
    ~MmsServerAdapter();
    static bool Available();
    QString CheckStart();
    QString Start();
    void Stop();
    void Pump();
    QString Validate(SlotId, const Value&) const;
    void Apply(const CommitResult&);
    void Audit(const QString& action, const QString& key = {}, const QString& reason = {});

private:
    // Keep vendor types and handles private to this translation unit.
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace iec61850sim::iedsim

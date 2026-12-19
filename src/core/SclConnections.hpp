#pragma once

#include "SclAnalysisService.hpp"

namespace iec61850sim
{
struct SclConnection
{
    Scl::NodeId control = Scl::NoNode;
    Scl::NodeId sender = Scl::NoNode;
    Scl::NodeId receiver = Scl::NoNode;
    Scl::NodeId unresolvedInput = Scl::NoNode;
    QString service, sourceName, targetName, controlName, identifier, addresses;
    int bound = 0;
    int candidates = 0;
    std::vector<int> links;
};

struct SclConnectionList
{
    std::vector<SclConnection> rows;
    QString statistics;
    bool limited = false;
    int totalRows = 0;
    int nextOffset = -1;
    bool coverageLimited = false;
};

struct SclConnectionMember
{
    QStringList cells;
    SclDescription description;
    Scl::NodeId member = Scl::NoNode;
    Scl::NodeId input = Scl::NoNode;
    bool candidate = false;
    QString mmsDomain, mmsItem;
    int arrayIndex = -1;
    std::vector<SclTaskDetail::Evidence> reception;
};

struct SclConnectionDetail
{
    struct Endpoint { QStringList cells; Scl::NodeId node; };
    QString title, description;
    std::vector<Endpoint> endpoints;
    bool endpointsLimited = false;
    std::vector<SclTaskDetail::Evidence> evidence;
    std::vector<SclConnectionMember> members;
    int total = 0;
    static constexpr int PageSize = 200;
};

SclConnectionList QuerySclConnections(const SclSnapshot& snapshot, Scl::NodeId scope,
    const QString& service, const QString& text, Scl::TaskControl* task);
SclConnectionList QuerySclConnectionsPage(const SclSnapshot& snapshot, Scl::NodeId scope,
    const QString& service, const QString& text, int offset, int pageSize, Scl::TaskControl* task);
SclConnectionDetail DescribeSclConnection(const SclSnapshot& snapshot, const SclConnection& connection,
    int offset, bool mappedOnly, Scl::TaskControl* task, bool publication = false);
SclConnectionDetail DescribeSclPublication(const SclSnapshot& snapshot, Scl::NodeId control,
    int offset, Scl::TaskControl* task);
QString SclStreamAddresses(const SclSnapshot& snapshot, Scl::NodeId control);
}

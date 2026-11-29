#pragma once

#include "SclSignalCatalog.hpp"
#include "SclDescriptionResolver.hpp"
#include <QHash>
#include <map>

namespace iec61850sim
{
struct SclBrowseIndex;
struct SclSnapshot;
struct SclUnitPresentation;

enum class SclTaskKind { Signal, Input, Goose, GooseInput, Sv, SvInput, Finding };

struct SclTaskRow
{
    SclTaskKind kind;
    int index;
};

struct SclTaskDetail
{
    struct Evidence { QString label; Scl::NodeId node; };
    struct Descriptions { QString label; SclDescription projection; };
    QString text;
    std::vector<Evidence> evidence;
    std::vector<Descriptions> descriptions;
    QStringList signalFields;
    QStringList signalUsage;
    std::shared_ptr<const SclUnitPresentation> units;
};

struct SclTaskIndex
{
    struct Usage
    {
        int reference;
        Scl::NodeId dataSet;
    };
    struct Stream
    {
        Scl::NodeId control;
        Scl::NodeId dataSet;
        std::vector<Scl::NodeId> endpoints;
        std::vector<Scl::NodeId> receivers;
    };
    struct Input
    {
        Scl::NodeId node;
        int dataReference = -1;
        int controlReference = -1;
        Scl::NodeId matchedStream = Scl::NoNode;
        bool inferred = false;
        bool ambiguousControl = false;
        std::vector<Scl::NodeId> publisherCandidates;
    };
    struct MemberLink
    {
        Scl::NodeId control;
        int memberReference;
        int input;
        bool bound = false; // Only existing control + member evidence establishes a binding.
        bool aggregate = false; // DO-level containment, rather than identical DA paths.
    };

    Scl::SignalCatalog catalog;
    std::vector<Scl::NodeId> signalDescriptionNodes; // Parallel to catalog.instances.
    QHash<Scl::NodeId, std::vector<int>> signalsByIed;
    std::map<std::pair<Scl::NodeId, QString>, std::vector<Usage>> usages;
    QHash<Scl::NodeId, std::vector<Scl::NodeId>> controlsByDataSet;
    std::vector<Stream> goose;
    std::vector<Stream> sv;
    std::vector<Input> inputs;
    std::vector<MemberLink> memberLinks;
    QHash<Scl::NodeId, std::vector<int>> linksByControl;
    QHash<Scl::NodeId, std::vector<int>> linksByInput;
    std::map<std::pair<Scl::NodeId, QString>, std::vector<int>> inputsBySignal;
    bool relationsLimited = false;

    static SclTaskIndex Build(const Scl::ReferenceAnalysis& analysis, const SclBrowseIndex& browse,
                              Scl::TaskControl* task);
};

QString SclTaskPath(const Scl::Document& document, Scl::NodeId node, bool full = false);
QString SclSignalCategory(const Scl::SignalDefinition& definition);
QStringList SclTaskCells(const SclSnapshot& snapshot, SclTaskRow row, bool fullSignal = false);
std::vector<SclTaskRow> FilterSclTaskRows(const SclSnapshot& snapshot, SclTaskKind kind, Scl::NodeId ied,
                                         const QString& text, Scl::TaskControl* task);
SclTaskDetail DescribeSclTaskRow(const SclSnapshot& snapshot, SclTaskRow row, Scl::TaskControl* task);
}

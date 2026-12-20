#pragma once

#include "SclVirtualCircuitQuery.hpp"
#include <QPointF>

namespace iec61850sim {
struct SclVirtualColumn {
    QString key, label;
    bool authorText = false;
};

struct SclVirtualRowKey {
    SclVirtualKey terminal;
    Scl::NodeId sender = Scl::NoNode, receiver = Scl::NoNode, issueNode = Scl::NoNode;
    SclVirtualService service = SclVirtualService::Unknown;
    QString rule;
    bool operator==(const SclVirtualRowKey& other) const;
};

struct SclVirtualRowPresentation {
    SclVirtualRowKey key;
    QStringList cells;
};

struct SclVirtualGraphNode { QPointF position; QString caption; Scl::NodeId focusIed = Scl::NoNode; };
struct SclVirtualGraphEdge { QPointF from, to; QString caption; bool confirmed = false; int row = -1; qreal offset = 0; };
struct SclVirtualGraphPlan {
    std::vector<SclVirtualGraphNode> nodes;
    std::vector<SclVirtualGraphEdge> edges;
    int drawnRows = 0, pageRows = 0;
};
struct SclVirtualExportContext {
    QString locale, displayOffset;
};

QString SclVirtualServiceText(SclVirtualService service);
QString SclVirtualSeverityText(SclVirtualSeverity severity);
QString SclVirtualShapeText(SclVirtualShape shape);
QString SclVirtualNodePath(const SclSnapshot& snapshot, Scl::NodeId id);
QString SclVirtualScopePath(const SclSnapshot& snapshot, const SclVirtualScope& scope);
QString SclVirtualCoverageText(Scl::Coverage coverage);
QList<SclVirtualColumn> SclVirtualColumns(SclVirtualPageKind kind);
int SclVirtualRowCount(const SclVirtualPage& page);
SclVirtualRowPresentation PresentSclVirtualRow(const SclSnapshot& snapshot, const SclVirtualPage& page, int row);
// No scene/items are created here. The full page projection is a worker task;
// selected-row projection is constant size for a locally selected edge.
SclVirtualGraphPlan BuildSclVirtualGraph(const SclSnapshot&,const SclVirtualPage&,int selectedRow=-1,Scl::TaskControl* task=nullptr);

// Replays a frozen result's exact filters. A limited current page may be exported
// with its coverage metadata; an incomplete all-matches export fails atomically.
QString ExportSclVirtualCsv(const SclSnapshot& snapshot, const SclVirtualPage& page,
    const QString& path, bool allMatches, Scl::TaskControl* task = nullptr, SclVirtualExportContext context = {});
}

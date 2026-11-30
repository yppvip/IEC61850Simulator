#pragma once
#include "SclDocument.hpp"

namespace Scl {
struct SourcePatch {
    NodeId node = NoNode;
    int begin = -1, end = -1;
    QByteArray expected, replacement;
    bool insertsVal = false; // node is the existing DAI, never a fabricated Val ID.
};
// A lexical primitive only. The edit service separately proves scope and permission.
SourcePatch MakeUnitValPatch(const Document&, const SourceIndex&, NodeId val,
                             const QString& literal, TaskControl* = nullptr);
SourcePatch MakeUnitValInsertion(const Document&, const SourceIndex&, NodeId dai,
                                 const QString& literal, TaskControl* = nullptr);
QByteArray ApplySourcePatches(const SourceIndex&, const QByteArray& sha256,
                             std::vector<SourcePatch>, TaskControl* = nullptr);
}

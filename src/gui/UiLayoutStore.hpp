#pragma once
#include <QByteArray>
#include <QString>
namespace ads { class CDockManager; }
namespace iec61850sim {
// A layout is local UI state. Never store document identities or service state here.
class UiLayoutStore final {
public:
    static bool Restore(ads::CDockManager*, const QString& prefix, int version,
        const QString& stateKey = "Layout", const QString& versionKey = "LayoutVersion",
        const QString& digestKey = "LayoutSha256");
    static void Save(ads::CDockManager*, const QString& prefix, int version,
        const QString& stateKey = "Layout", const QString& versionKey = "LayoutVersion",
        const QString& digestKey = "LayoutSha256");
    static void Backup(const QString& prefix, const QString& reason);
};
}

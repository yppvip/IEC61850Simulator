#pragma once
#include <QStringList>
#include <atomic>
#include <memory>
namespace iec61850sim {
struct UiLogResult {QStringList lines;bool limited=false,cancelled=false;QString error;};
UiLogResult ReadApplicationLog(const QString& path,const QString& search,const QString& level,int rows,bool fullSearch,const std::shared_ptr<std::atomic_bool>& cancel);
bool ExportApplicationLog(const QString& source,const QString& target,QString* error);
}

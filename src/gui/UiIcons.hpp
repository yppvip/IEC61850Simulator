#pragma once
#include <QIcon>

// The explicit initializer keeps the qrc object linked from the static library.
void InitializeUiResources();
namespace iec61850sim {
QIcon UiIcon(const QString& name);
}
